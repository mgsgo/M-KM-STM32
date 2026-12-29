// SPDX-License-Identifier: MIT
// Copyright (c) 2026 mgsgo
//
// SLAVE PC role (spec 08 section 8): a PC with a SLAVE board plugged in. Shows whether
// PC A controls this PC and can ask for control to go back to PC A.

using System;
using System.Drawing;
using System.Windows.Forms;

namespace UsbKm.WinHost
{
    internal sealed class SlavePcRole : RoleBase
    {
        private const int HotkeyId = 1;

        private readonly TrayIconSet iconSet = new TrayIconSet(true);
        private readonly Icon glyphOff;
        private readonly Icon glyphWarning;
        private readonly Icon glyphLocal;
        private readonly Icon glyphRemote;

        private readonly HotkeySink hotkeySink;
        private string hotkeyLabel = string.Empty;

        private NotifyIcon tray;
        private ToolStripMenuItem statusLine;
        private ToolStripMenuItem backItem;
        private ToolStripMenuItem autostartItem;
        private readonly System.Windows.Forms.Timer timer;

        private SlaveHid device;
        private bool present;
        private bool selected;
        private long nextOpenMs;
        private long nextRoleCheckMs;
        private long backCheckDueMs = -1;
        private bool shutDown;
        private readonly System.Diagnostics.Stopwatch clock = System.Diagnostics.Stopwatch.StartNew();

        public SlavePcRole(bool autoDetected, Settings settings)
            : base(autoDetected)
        {
            // 1.
            DiagLog.Event("role: SLAVE PC" + (autoDetected ? " (auto)" : string.Empty));
            glyphOff = iconSet.Paint(Color.Gray, "-");
            glyphWarning = iconSet.Paint(Color.DarkOrange, "!");
            glyphLocal = iconSet.Paint(Color.SeaGreen, "B");
            glyphRemote = iconSet.Paint(Color.RoyalBlue, "A");

            // 2. hotkey on a hidden window
            hotkeySink = new HotkeySink(delegate { UiDispatcher.Run(BackToPcA); });
            string text = (settings.HotkeyCombo ?? string.Empty).Trim();
            bool needWarning = false;
            if (text.Length > 0)
            {
                HotkeySpec spec = null;
                try
                {
                    spec = HotkeySpec.Parse(text);
                }
                catch (FormatException)
                {
                    spec = null;
                }
                if (spec != null && hotkeySink.Bind(HotkeyId, spec))
                {
                    hotkeyLabel = text;
                }
                else
                {
                    DiagLog.Event("hotkey " + text + " could not be registered");
                    needWarning = true;
                }
            }

            // 3. menu
            BuildTray();
            if (needWarning)
            {
                tray.ShowBalloonTip(3000, "UsbKmHost",
                    "단축키 " + text + "를 등록할 수 없습니다 (다른 프로그램이 사용 중이거나 잘못된 형식).",
                    ToolTipIcon.Warning);
            }

            // 4. poll
            nextRoleCheckMs = Now() + 2000;
            timer = UiTimer.Every(300, Sample);
            UiDispatcher.Run(Sample);
        }

        private long Now()
        {
            return clock.ElapsedMilliseconds;
        }

        private void BuildTray()
        {
            ContextMenuStrip menu = new ContextMenuStrip();
            statusLine = Item(string.Empty, null);
            statusLine.Enabled = false;
            menu.Items.Add(statusLine);
            backItem = Item("PC A로 돌아가기" + (hotkeyLabel.Length > 0 ? "  (" + hotkeyLabel + ")" : string.Empty),
                delegate { BackToPcA(); });
            menu.Items.Add(backItem);
            menu.Items.Add(new ToolStripSeparator());
            autostartItem = Item("로그인 시 자동 시작", delegate
            {
                LogonStart.SetRunEntry(!LogonStart.RunEntryExists());
            });
            menu.Items.Add(autostartItem);
            menu.Items.Add(Item("설정 파일 열기", delegate { AppEnv.OpenIniInNotepad(); }));
            menu.Items.Add(Item("SLAVE 부트로더 진입 (펌웨어 업데이트)", delegate { EnterSlaveBootloader(); }));
            menu.Items.Add(new ToolStripSeparator());
            menu.Items.Add(Item("종료", delegate { EndRole(RoleKind.None); }));
            menu.Opening += delegate
            {
                try
                {
                    autostartItem.Checked = LogonStart.RunEntryExists() || LogonStart.HasScheduledTask();
                }
                catch (Exception ex)
                {
                    DiagLog.Event("autostart state error: " + ex.Message);
                }
            };

            tray = new NotifyIcon();
            tray.ContextMenuStrip = menu;
            tray.Icon = glyphOff;
            tray.Text = "UsbKmHost";
            tray.DoubleClick += delegate { UiDispatcher.Run(BackToPcA); };
            tray.Visible = true;
        }

        // ---- poll (8.2) ---------------------------------------------------------------

        private void Sample()
        {
            if (shutDown)
            {
                return;
            }
            long now = Now();

            if (AutoDetected && now >= nextRoleCheckMs)
            {
                nextRoleCheckMs = now + 2000;
                if (DeviceScan.IsMasterAttached())
                {
                    DiagLog.Event("MASTER found on this PC - switching to PC A role");
                    EndRole(RoleKind.PcA);
                    return;
                }
            }

            if (device == null && now >= nextOpenMs)
            {
                try
                {
                    device = SlaveHid.TryAttach();
                }
                catch (Exception ex)
                {
                    DiagLog.Event("SLAVE open error: " + ex.Message);
                    device = null;
                }
                if (device == null)
                {
                    nextOpenMs = now + 2000;
                }
                else
                {
                    DiagLog.Event("SLAVE opened");
                }
            }

            present = false;
            if (device != null)
            {
                if (device.Refresh())
                {
                    present = true;
                }
                else
                {
                    device.Dispose();
                    device = null;
                    DiagLog.Event("SLAVE lost");
                    nextOpenMs = now + 1000;
                }
            }
            bool nowSelected = present && device.Selected;

            if (backCheckDueMs >= 0 && now >= backCheckDueMs)
            {
                backCheckDueMs = -1;
                if (nowSelected)
                {
                    Report("back to PC A: MASTER did not switch", 3000, "PC A로 돌아가지 못함", "MASTER가 요청을 처리하지 않았습니다. MASTER 펌웨어 2.01 이상이 필요합니다.", ToolTipIcon.Warning);
                }
            }

            if (nowSelected != selected)
            {
                selected = nowSelected;
                if (!selected)
                {
                    DiagLog.Event("this PC is local");
                }
                else
                {
                    Report("PC A controls this PC", 1500, "UsbKmHost", "PC A가 이 PC를 제어합니다.", ToolTipIcon.Info);
                }
            }

            RefreshUi();
        }

        /// <summary>Diag line plus a tray balloon.</summary>
        private void Report(string diagLine, int balloonMs, string title, string text, ToolTipIcon kind)
        {
            DiagLog.Event(diagLine);
            tray.ShowBalloonTip(balloonMs, title, text, kind);
        }

        // ---- back to PC A (8.3) -----------------------------------------------------------

        private void BackToPcA()
        {
            if (shutDown)
            {
                return;
            }
            string problem = null;
            if (!present)
            {
                problem = "SLAVE 보드가 이 PC에 연결되어 있지 않습니다.";
            }
            else if (device.Version < 0x0101)
            {
                problem = "SLAVE 펌웨어 1.01 이상이 필요합니다 (현재 " + StatusRecord.VersionText(device.Version) + ").";
            }
            else if ((device.StateBits & StatusRecord.SlaveMasterSeen) == 0)
            {
                problem = "SLAVE와 MASTER의 연결이 끊겨 있습니다.";
            }
            else if (!selected)
            {
                problem = "이 PC는 지금 PC A의 제어를 받고 있지 않습니다.";
            }
            if (problem != null)
            {
                tray.ShowBalloonTip(2000, "PC A로 돌아가기", problem, ToolTipIcon.Info);
                return;
            }

            DiagLog.Event("back to PC A requested");
            if (!device.SendCommand(SlaveHid.CmdBackToPcA, 'P', 'A'))
            {
                tray.ShowBalloonTip(2000, "PC A로 돌아가기", "SLAVE에 요청을 보내지 못했습니다.", ToolTipIcon.Warning);
                return;
            }
            backCheckDueMs = Now() + 800;
        }

        // ---- bootloader (8.6) ------------------------------------------------------------

        private void EnterSlaveBootloader()
        {
            if (!present || device == null)
            {
                return;
            }
            DialogResult r = MessageBox.Show(
                "SLAVE를 부트로더(펌웨어 업데이트 모드)로 전환합니다.\n업데이트 후 리셋하거나 USB를 다시 꽂으면 돌아옵니다.\n계속할까요?",
                "UsbKmHost", MessageBoxButtons.OKCancel, MessageBoxIcon.Question);
            if (r == DialogResult.OK && device != null)
            {
                device.SendCommand(SlaveHid.CmdBootloader, 'B', 'L');
            }
        }

        // ---- UI text (8.4) ----------------------------------------------------------------

        private void RefreshUi()
        {
            if (shutDown)
            {
                return;
            }
            try
            {
                string state;
                Icon icon;
                if (!present)
                {
                    icon = glyphOff;
                    state = "SLAVE 없음";
                }
                else if ((device.StateBits & StatusRecord.SlaveMasterSeen) == 0)
                {
                    icon = glyphWarning;
                    state = "MASTER 연결 끊김";
                }
                else if (selected)
                {
                    icon = glyphRemote;
                    state = "PC A가 제어 중";
                }
                else
                {
                    icon = glyphLocal;
                    state = "이 PC 사용 중";
                }
                if (present)
                {
                    state += " (SLAVE fw " + StatusRecord.VersionText(device.Version) + ")";
                }
                statusLine.Text = "SLAVE PC: " + state;
                tray.Icon = icon;
                tray.Text = TrayText.Tooltip("UsbKmHost (SLAVE PC): " + state);
                backItem.Enabled = selected;
            }
            catch (Exception ex)
            {
                DiagLog.Event("ui update error: " + ex.Message);
            }
        }

        // ---- exit --------------------------------------------------------------------------

        protected override void Shutdown()
        {
            shutDown = true;
            timer.Stop();
            timer.Dispose();
            hotkeySink.Dispose();
            if (device != null)
            {
                device.Dispose();
                device = null;
            }
            tray.Visible = false;
            tray.Dispose();
            iconSet.Dispose();
        }

        /// <summary>Hidden window that receives WM_HOTKEY (spec 08 section 8.5).</summary>
        private sealed class HotkeySink : NativeWindow, IDisposable
        {
            private readonly Action hotkeyHandler;
            private int registeredId = -1;

            public HotkeySink(Action hotkeyHandler)
            {
                this.hotkeyHandler = hotkeyHandler;
                CreateHandle(new CreateParams());
            }

            public bool Bind(int id, HotkeySpec spec)
            {
                if (WinApi.RegisterHotKey(Handle, id, (uint)spec.RegisterModifiers(), (uint)spec.VirtualKey))
                {
                    registeredId = id;
                    return true;
                }
                return false;
            }

            protected override void WndProc(ref Message m)
            {
                if (m.Msg == WinApi.WM_HOTKEY && m.WParam.ToInt64() == registeredId && registeredId >= 0)
                {
                    hotkeyHandler();
                    return;
                }
                base.WndProc(ref m);
            }

            public void Dispose()
            {
                if (registeredId >= 0)
                {
                    WinApi.UnregisterHotKey(Handle, registeredId);
                    registeredId = -1;
                }
                if (Handle != IntPtr.Zero)
                {
                    DestroyHandle();
                }
            }
        }
    }
}
