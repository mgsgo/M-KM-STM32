// SPDX-License-Identifier: MIT
// Copyright (c) 2026 mgsgo
//
// Low-level keyboard and mouse hooks of the PC A role (spec 08 section 6).
// Both hooks are installed from one background thread that pumps messages for them. Windows drops a
// low-level hook whose callback is slow, so callbacks only update state, queue
// frames on the link and fire the hotkey event; everything else runs on the UI thread.

using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Threading;
using System.Windows.Forms;

namespace UsbKm.WinHost
{
    internal sealed class HookInput
    {
        private const uint WakeMessage = WinApi.WM_APP + 1;
        private const int WatchdogMs = 500;
        private const int ReinstallHoldOffMs = 5000;

        /// <summary>Fired on the hook thread when the hotkey goes down. Handlers must only post.</summary>
        public event Action HotkeyHit;

        private readonly MasterChannel link;
        private readonly object captureLock = new object();
        private readonly KeyboardReportState keyboard = new KeyboardReportState();
        private readonly KeyboardReportState.FrameSink queueFrame;
        private readonly HashSet<int> keysPressedLocally = new HashSet<int>();
        private readonly WinApi.LowLevelProc keyboardProc;
        private readonly WinApi.LowLevelProc mouseProc;

        private volatile HotkeySpec hotkey = HotkeySpec.CreateDefault();
        private volatile bool loopback;
        private volatile bool remote;
        private volatile bool sessionLocked;
        private volatile bool reinstallPending;
        private volatile bool shuttingDown;

        private int heldButtons;
        private int buttonsPressedLocally;
        private int wheelRemainder;
        private int panRemainder;

        // Modifier keys tracked from the hook, in HID modifier-bit order:
        // left Ctrl, Shift, Alt, Win, then the same four on the right.
        private static readonly int[] ModifierVks = { 0xA2, 0xA0, 0xA4, 0x5B, 0xA3, 0xA1, 0xA5, 0x5C };
        private readonly bool[] modifierDown = new bool[8];
        private bool swallowHotkeyRelease;

        private Thread hooksThread;
        private uint hookThreadId;
        private IntPtr keyboardHook = IntPtr.Zero;
        private IntPtr mouseHook = IntPtr.Zero;
        private int lastCallbackTick;
        private int lastInstallTick;
        private string startError;

        public HookInput(MasterChannel link)
        {
            this.link = link;
            queueFrame = link.QueueFrame;
            keyboardProc = KeyboardCallback;
            mouseProc = MouseCallback;
        }

        public bool LoopbackMode
        {
            get { return loopback; }
            set { loopback = value; }
        }

        public HotkeySpec HotkeyCombo
        {
            get { return hotkey; }
            set { hotkey = value; }
        }

        public bool IsRemote { get { return remote; } }

        /// <summary>Set while the session is locked; missing input is expected then.</summary>
        public bool SessionLocked
        {
            get { return sessionLocked; }
            set { sessionLocked = value; }
        }

        public void ScheduleHookReinstall()
        {
            reinstallPending = true;
            WakeHookThread();
        }

        // ---- start / stop -------------------------------------------------------

        public void Engage()
        {
            using (ManualResetEvent ready = new ManualResetEvent(false))
            {
                hooksThread = new Thread(delegate() { RunHookThread(ready); });
                hooksThread.IsBackground = true;
                hooksThread.Name = "input hooks";
                hooksThread.SetApartmentState(ApartmentState.STA);
                hooksThread.Start();
                if (!ready.WaitOne(5000))
                {
                    throw new InvalidOperationException("hook thread did not start");
                }
            }
            if (startError != null)
            {
                throw new InvalidOperationException(startError);
            }
        }

        public void Stop()
        {
            if (remote)
            {
                GoLocal();
            }
            shuttingDown = true;
            WakeHookThread();
            if (hooksThread != null)
            {
                hooksThread.Join(2000);
            }
        }

        private void WakeHookThread()
        {
            if (hookThreadId != 0)
            {
                WinApi.PostThreadMessage(hookThreadId, WakeMessage, IntPtr.Zero, IntPtr.Zero);
            }
        }

        private void RunHookThread(ManualResetEvent ready)
        {
            hookThreadId = WinApi.GetCurrentThreadId();
            string err = InstallHooks();
            if (err != null)
            {
                startError = err;
                ready.Set();
                return;
            }
            UIntPtr timer = WinApi.SetTimer(IntPtr.Zero, UIntPtr.Zero, WatchdogMs, IntPtr.Zero);
            ready.Set();

            WinApi.MSG msg;
            while (WinApi.GetMessage(out msg, IntPtr.Zero, 0, 0) > 0)
            {
                if (msg.message == WinApi.WM_TIMER || msg.message == WakeMessage)
                {
                    if (shuttingDown)
                    {
                        break;
                    }
                    Watchdog();
                    continue;
                }
                WinApi.TranslateMessage(ref msg);
                WinApi.DispatchMessage(ref msg);
            }
            WinApi.KillTimer(IntPtr.Zero, timer);
            RemoveHooks();
        }

        private string InstallHooks()
        {
            IntPtr module = WinApi.GetModuleHandle(null);
            keyboardHook = WinApi.SetWindowsHookEx(WinApi.WH_KEYBOARD_LL, keyboardProc, module, 0);
            int errKbd = keyboardHook == IntPtr.Zero ? Marshal.GetLastWin32Error() : 0;
            mouseHook = WinApi.SetWindowsHookEx(WinApi.WH_MOUSE_LL, mouseProc, module, 0);
            int errMouse = mouseHook == IntPtr.Zero ? Marshal.GetLastWin32Error() : 0;
            if (keyboardHook == IntPtr.Zero || mouseHook == IntPtr.Zero)
            {
                RemoveHooks();
                return string.Format("SetWindowsHookEx failed: {0}/{1}", errKbd, errMouse);
            }
            int now = Environment.TickCount;
            lastCallbackTick = now;
            lastInstallTick = now;
            return null;
        }

        private void RemoveHooks()
        {
            if (keyboardHook != IntPtr.Zero)
            {
                WinApi.UnhookWindowsHookEx(keyboardHook);
                keyboardHook = IntPtr.Zero;
            }
            if (mouseHook != IntPtr.Zero)
            {
                WinApi.UnhookWindowsHookEx(mouseHook);
                mouseHook = IntPtr.Zero;
            }
        }

        private void Watchdog()
        {
            if (reinstallPending)
            {
                reinstallPending = false;
                Reinstall("requested");
                return;
            }
            int now = Environment.TickCount;
            if (sessionLocked || unchecked(now - lastInstallTick) <= ReinstallHoldOffMs)
            {
                return;
            }
            WinApi.LASTINPUTINFO info = new WinApi.LASTINPUTINFO();
            info.cbSize = (uint)Marshal.SizeOf(typeof(WinApi.LASTINPUTINFO));
            if (!WinApi.GetLastInputInfo(ref info))
            {
                return;
            }
            int lastInput = unchecked((int)info.dwTime);
            int missed = unchecked(lastInput - lastCallbackTick);
            if (missed > 1000 && unchecked(now - lastInput) > 300)
            {
                Reinstall(string.Format("hooks missed input for {0} ms", missed));
            }
        }

        private void Reinstall(string reason)
        {
            RemoveHooks();
            string err = InstallHooks();
            if (err == null)
            {
                DiagLog.Event("hooks reinstalled ({0})", reason);
            }
            else
            {
                lastInstallTick = Environment.TickCount; // restart the 5 s hold-off
                DiagLog.Event("hook reinstall failed ({0}): {1}", reason, err);
            }
        }

        // ---- modes ----------------------------------------------------------------

        public void GoRemote()
        {
            SetMode(true);
        }

        public void GoLocal()
        {
            SetMode(false);
        }

        private void SetMode(bool toRemote)
        {
            lock (captureLock)
            {
                if (remote == toRemote)
                {
                    return;
                }
                ClearReportState();
                link.ResetAndRelease();
                remote = toRemote;
            }
            if (toRemote && !loopback)
            {
                System.Drawing.Rectangle area = Screen.PrimaryScreen.Bounds;
                WinApi.SetCursorPos(area.X + area.Width / 2, area.Y + area.Height / 2); // park the pointer mid-screen
            }
            DiagLog.Event(toRemote ? "capture -> remote" : "capture -> local");
        }

        /// <summary>Remote and switching to another SLAVE.</summary>
        public void ReAim()
        {
            lock (captureLock)
            {
                ClearReportState();
                link.ResetAndRelease();
            }
        }

        private void ClearReportState()
        {
            keyboard.Reset();
            heldButtons = 0;
            wheelRemainder = 0;
            panRemainder = 0;
        }

        // ---- keyboard ---------------------------------------------------------------

        private IntPtr KeyboardCallback(int code, IntPtr wParam, IntPtr lParam)
        {
            lastCallbackTick = Environment.TickCount;
            if (code < 0)
            {
                return WinApi.CallNextHookEx(IntPtr.Zero, code, wParam, lParam);
            }
            try
            {
                if (HandleKeyboard(lParam))
                {
                    return new IntPtr(1);
                }
            }
            catch (Exception ex)
            {
                DiagLog.Event("keyboard hook error: " + ex.Message);
            }
            return WinApi.CallNextHookEx(IntPtr.Zero, code, wParam, lParam);
        }

        /// <summary>Returns true when the event is swallowed.</summary>
        private bool HandleKeyboard(IntPtr lParam)
        {
            int vk = Marshal.ReadInt32(lParam, 0);
            int scan = Marshal.ReadInt32(lParam, 4);
            int flags = Marshal.ReadInt32(lParam, 8);
            bool up = (flags & 0x80) != 0;
            bool injected = (flags & 0x10) != 0;
            bool extended = (flags & 0x01) != 0;
            bool down = !up;

            int slot = Array.IndexOf(ModifierVks, vk);
            if (slot >= 0)
            {
                modifierDown[slot] = down;
            }

            HotkeySpec hk = hotkey;
            if (vk == hk.VirtualKey)
            {
                if (down && ModifierHeld(0) == hk.Ctrl && ModifierHeld(1) == hk.Shift
                    && ModifierHeld(2) == hk.Alt && ModifierHeld(3) == hk.Win)
                {
                    swallowHotkeyRelease = true;
                    Action h = HotkeyHit;
                    if (h != null)
                    {
                        h();
                    }
                    return true;
                }
                if (up && swallowHotkeyRelease)
                {
                    swallowHotkeyRelease = false;
                    return true;
                }
            }

            lock (captureLock)
            {
                if (!ForwardsInput(injected))
                {
                    TrackLocalKey(vk, down);
                    return false;
                }

                if (up && keysPressedLocally.Remove(vk))
                {
                    return false; // PC A must see the release of a key pressed before switching
                }

                int usage = ScanTable.Translate(vk, scan, extended);
                if (usage > 0)
                {
                    keyboard.OnKey(usage, down, queueFrame);
                }
                else if (usage < 0)
                {
                    keyboard.OnConsumer(-usage, down, queueFrame);
                }
                return true;
            }
        }

        /// <summary>Remote mode takes the event; in loop-test mode only injected (SendInput) events.</summary>
        private bool ForwardsInput(bool injected)
        {
            return remote && (injected || !loopback);
        }

        /// <summary>
        /// Input that stays on PC A. A key or button pressed while local is remembered, so that
        /// its release is also left to PC A after a switch; any release forgets it.
        /// </summary>
        private void TrackLocalKey(int vk, bool down)
        {
            if (!down)
            {
                keysPressedLocally.Remove(vk);
            }
            else if (!remote)
            {
                keysPressedLocally.Add(vk);
            }
        }

        private void TrackLocalButton(int bit, bool down)
        {
            if (!down)
            {
                buttonsPressedLocally &= ~bit;
            }
            else if (!remote)
            {
                buttonsPressedLocally |= bit;
            }
        }

        /// <summary>Left or right key of modifier group g (0 Ctrl, 1 Shift, 2 Alt, 3 Win) is down.</summary>
        private bool ModifierHeld(int g)
        {
            return modifierDown[g] || modifierDown[g + 4];
        }

        // ---- mouse --------------------------------------------------------------------

        private IntPtr MouseCallback(int code, IntPtr wParam, IntPtr lParam)
        {
            lastCallbackTick = Environment.TickCount;
            if (code < 0)
            {
                return WinApi.CallNextHookEx(IntPtr.Zero, code, wParam, lParam);
            }
            try
            {
                if (HandleMouse(wParam.ToInt32(), lParam))
                {
                    return new IntPtr(1);
                }
            }
            catch (Exception ex)
            {
                DiagLog.Event("mouse hook error: " + ex.Message);
            }
            return WinApi.CallNextHookEx(IntPtr.Zero, code, wParam, lParam);
        }

        private bool HandleMouse(int message, IntPtr lParam)
        {
            int x = Marshal.ReadInt32(lParam, 0);
            int y = Marshal.ReadInt32(lParam, 4);
            int mouseData = Marshal.ReadInt32(lParam, 8);
            int flags = Marshal.ReadInt32(lParam, 12);
            bool injected = (flags & 0x01) != 0;

            int bit = 0;
            bool isButton = true;
            bool down = false;
            switch (message)
            {
                case WinApi.WM_LBUTTONDOWN: bit = 0x01; down = true; break;
                case WinApi.WM_LBUTTONUP: bit = 0x01; break;
                case WinApi.WM_RBUTTONDOWN: bit = 0x02; down = true; break;
                case WinApi.WM_RBUTTONUP: bit = 0x02; break;
                case WinApi.WM_MBUTTONDOWN: bit = 0x04; down = true; break;
                case WinApi.WM_MBUTTONUP: bit = 0x04; break;
                case WinApi.WM_XBUTTONDOWN: bit = XBit(mouseData); down = true; break;
                case WinApi.WM_XBUTTONUP: bit = XBit(mouseData); break;
                default: isButton = false; break;
            }

            lock (captureLock)
            {
                if (!ForwardsInput(injected))
                {
                    if (isButton)
                    {
                        TrackLocalButton(bit, down);
                    }
                    return false;
                }

                if (isButton && !down && (buttonsPressedLocally & bit) != 0)
                {
                    buttonsPressedLocally &= ~bit;
                    return false;
                }

                switch (message)
                {
                    case WinApi.WM_MOUSEMOVE:
                        WinApi.POINT cur;
                        if (WinApi.GetCursorPos(out cur))
                        {
                            int dx = x - cur.X;
                            int dy = y - cur.Y;
                            if (dx != 0 || dy != 0)
                            {
                                link.AddMotion(dx, dy);
                            }
                        }
                        break;
                    case WinApi.WM_MOUSEWHEEL:
                        wheelRemainder += (short)((mouseData >> 16) & 0xFFFF);
                        if (wheelRemainder / 120 != 0)
                        {
                            link.AddScroll(wheelRemainder / 120, 0);
                            wheelRemainder %= 120;
                        }
                        break;
                    case WinApi.WM_MOUSEHWHEEL:
                        panRemainder += (short)((mouseData >> 16) & 0xFFFF);
                        if (panRemainder / 120 != 0)
                        {
                            link.AddScroll(0, panRemainder / 120);
                            panRemainder %= 120;
                        }
                        break;
                    default:
                        if (isButton)
                        {
                            heldButtons = down ? (heldButtons | bit) : (heldButtons & ~bit);
                            link.SetButtons(heldButtons);
                        }
                        break;
                }
                return true;
            }
        }

        private static int XBit(int mouseData)
        {
            return ((mouseData >> 16) & 0xFFFF) == 1 ? 0x08 : 0x10;
        }
    }
}
