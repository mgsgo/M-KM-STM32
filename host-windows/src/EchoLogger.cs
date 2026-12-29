// SPDX-License-Identifier: MIT
// Copyright (c) 2026 mgsgo
//
// Loop-test echo logger (spec 08 section 6.6, only with /looptest and /log).
// Receives raw input from a SLAVE plugged into this same PC and writes what it
// sees to the verbose log, so the end-to-end test can compare sent and received input.

using System;
using System.Collections.Generic;
using System.Globalization;
using System.Runtime.InteropServices;
using System.Windows.Forms;

namespace UsbKm.WinHost
{
    internal sealed class EchoLogger : NativeWindow, IDisposable
    {
        private const ushort RI_KEY_BREAK = 0x01;
        private const ushort RI_KEY_E0 = 0x02;

        private readonly Dictionary<IntPtr, bool> deviceIsSlave = new Dictionary<IntPtr, bool>();
        private readonly int rawHeaderBytes = IntPtr.Size == 8 ? 24 : 16;

        public void Begin()
        {
            CreateHandle(new CreateParams());
            // Generic Desktop page: usage 6 = keyboard, usage 2 = mouse; delivered even in the background.
            WinApi.RAWINPUTDEVICE[] wanted = { SinkFor(6), SinkFor(2) };
            uint entrySize = (uint)Marshal.SizeOf(typeof(WinApi.RAWINPUTDEVICE));
            if (!WinApi.RegisterRawInputDevices(wanted, (uint)wanted.Length, entrySize))
            {
                DiagLog.Verbose("RegisterRawInputDevices failed");
            }
        }

        private WinApi.RAWINPUTDEVICE SinkFor(ushort usage)
        {
            WinApi.RAWINPUTDEVICE entry = new WinApi.RAWINPUTDEVICE();
            entry.usUsagePage = 1;
            entry.usUsage = usage;
            entry.dwFlags = WinApi.RIDEV_INPUTSINK;
            entry.hwndTarget = Handle;
            return entry;
        }

        public void Dispose()
        {
            if (Handle == IntPtr.Zero)
            {
                return;
            }
            DestroyHandle();
        }

        protected override void WndProc(ref Message m)
        {
            if (m.Msg == WinApi.WM_INPUT)
            {
                EchoOne(m.LParam);
            }
            base.WndProc(ref m);
        }

        /// <summary>One WM_INPUT message; a failure only costs the echo line.</summary>
        private void EchoOne(IntPtr rawInputHandle)
        {
            try
            {
                HandleInput(rawInputHandle);
            }
            catch (Exception ex)
            {
                DiagLog.Verbose("echo error: " + ex.Message);
            }
        }

        private static ushort U16(IntPtr block, int offset)
        {
            return unchecked((ushort)Marshal.ReadInt16(block, offset));
        }

        private void HandleInput(IntPtr rawInputHandle)
        {
            uint header = (uint)rawHeaderBytes;
            uint needed = 0;
            WinApi.GetRawInputData(rawInputHandle, WinApi.RID_INPUT, IntPtr.Zero, ref needed, header);
            if (needed == 0)
            {
                return;
            }
            IntPtr block = Marshal.AllocHGlobal((int)needed);
            try
            {
                bool failed = WinApi.GetRawInputData(rawInputHandle, WinApi.RID_INPUT, block, ref needed, header) == uint.MaxValue;
                if (failed || !FromSlaveBoard(Marshal.ReadIntPtr(block, 8)))
                {
                    return;
                }
                uint kind = (uint)Marshal.ReadInt32(block, 0);
                int at = rawHeaderBytes;
                if (kind == WinApi.RIM_TYPEKEYBOARD)
                {
                    // RAWKEYBOARD: MakeCode, Flags, Reserved, VKey (USHORT each), Message, ExtraInformation
                    ushort keyFlags = U16(block, at + 2);
                    string scanText = (U16(block, at) & 0xFF).ToString("X2");
                    string vkText = (U16(block, at + 6) & 0xFF).ToString("X2");
                    DiagLog.Verbose(string.Format(CultureInfo.InvariantCulture, "ECHO KEY scan={0}{1} vk=0x{2} {3}",
                        (keyFlags & RI_KEY_E0) != 0 ? "E0 " : string.Empty, scanText, vkText,
                        (keyFlags & RI_KEY_BREAK) == 0 ? "down" : "up"));
                }
                else if (kind == WinApi.RIM_TYPEMOUSE)
                {
                    // RAWMOUSE: usFlags, pad, usButtonFlags, usButtonData, ulRawButtons, lLastX, lLastY
                    DiagLog.Verbose(string.Format(CultureInfo.InvariantCulture, "ECHO MOUSE dx={0} dy={1} btnflags=0x{2} data={3}",
                        Marshal.ReadInt32(block, at + 12), Marshal.ReadInt32(block, at + 16),
                        U16(block, at + 4).ToString("X"), Marshal.ReadInt16(block, at + 6)));
                }
            }
            finally
            {
                Marshal.FreeHGlobal(block);
            }
        }

        private bool FromSlaveBoard(IntPtr device)
        {
            bool result;
            if (deviceIsSlave.TryGetValue(device, out result))
            {
                return result;
            }
            result = false;
            uint chars = 0;
            WinApi.GetRawInputDeviceInfo(device, WinApi.RIDI_DEVICENAME, IntPtr.Zero, ref chars);
            if (chars > 0)
            {
                IntPtr name = Marshal.AllocHGlobal((int)(chars + 1) * 2);
                try
                {
                    if ((int)WinApi.GetRawInputDeviceInfo(device, WinApi.RIDI_DEVICENAME, name, ref chars) > 0)
                    {
                        string s = Marshal.PtrToStringUni(name) ?? string.Empty;
                        result = s.ToLowerInvariant().Contains(DeviceScan.SlaveHidMatch);
                    }
                }
                finally
                {
                    Marshal.FreeHGlobal(name);
                }
            }
            deviceIsSlave[device] = result;
            return result;
        }
    }
}
