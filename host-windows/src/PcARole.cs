// SPDX-License-Identifier: MIT
// Copyright (c) 2026 mgsgo
//
// PC A role (spec 08 section 4): the PC with the physical keyboard and mouse and
// the MASTER board. Captures input, follows the MASTER's target and offers switching.

using System;
using System.Drawing;
using System.Threading;
using System.Windows.Forms;
using Microsoft.Win32;

namespace UsbKm.WinHost
{
    internal sealed class PcARole : RoleBase
    {
        private readonly bool loopback;
        private readonly UiDispatcher ui;
        private readonly TrayIconSet iconSet = new TrayIconSet(false);
        private readonly Icon glyphOff;
        private readonly Icon glyphLocal;
        private readonly Icon[] glyphSlave = new Icon[4];

        private readonly MasterChannel link;
        private readonly HookInput capture;
        private EchoLogger echo;
        private HotkeySpec hotkey = HotkeySpec.CreateDefault();

        private NotifyIcon tray;
        private ToolStripMenuItem statusLine;
        private ToolStripMenuItem stepItem;
        private readonly ToolStripMenuItem[] targetMenu = new ToolStripMenuItem[4];
        private System.Windows.Forms.Timer timer;

        private StatusRecord last = new StatusRecord();
        private int reportedTarget = -1;
        private int currentTarget;
        private bool slaveOnThisPc;
        private bool lastRejected;
        private int noMasterSeconds;
        private bool shutDown;

        private SessionSwitchEventHandler sessionSwitchHandler;
        private PowerModeChangedEventHandler powerModeHandler;
        private SessionEndingEventHandler sessionEndingHandler;

        public PcARole(bool autoDetected, Settings settings)
            : base(autoDetected)
        {
            loopback = AppEnv.LoopbackMode;

            // 1. role lines
            DiagLog.Event("role: PC A" + (autoDetected ? " (auto)" : string.Empty));
            if (loopback)
            {
                DiagLog.Event("looptest mode");
            }

            // 2. a UI marshaller that is guaranteed to run callbacks on this thread
            ui = new UiDispatcher();

            // 3. icons
            glyphOff = iconSet.Paint(Color.Gray, "-");
            glyphLocal = iconSet.Paint(Color.SeaGreen, "A");
            for (int n = 1; n <= 3; n++)
            {
                glyphSlave[n] = iconSet.Paint(Color.RoyalBlue, n.ToString());
            }

            // 4. link worker (its threads start at once)
            link = new MasterChannel();
            link.Launch();

            // 5. input capture
            capture = new HookInput(link);
            capture.LoopbackMode = loopback;
            capture.Engage();

            // 6. hotkey
            try
            {
                HotkeySpec parsed = HotkeySpec.Parse(settings.HotkeyCombo);
                if (parsed != null)
                {
                    hotkey = parsed;
                    DiagLog.Event("hotkey " + parsed.Text);
                }
            }
            catch (Exception ex)
            {
                DiagLog.Event("hotkey error: " + ex.Message);
            }
            capture.HotkeyCombo = hotkey;

            // 7. loop-test echo logger
            if (loopback && AppEnv.VerboseLog)
            {
                echo = new EchoLogger();
                echo.Begin();
            }

            // 8. tray
            BuildTray();

            // 9. only now listen to the hook and link events
            capture.HotkeyHit += OnHotkeyFromHook;
            link.StatusUpdated += OnStatusFromLink;

            // 10. resync: the first status may have arrived before the subscription
            StatusRecord current = link.CurrentStatus();
            ui.Post(delegate { HandleStatus(current); });

            // 11. periodic check and system events
            timer = UiTimer.Every(1000, PeriodicCheck);
            sessionSwitchHandler = delegate(object s, SessionSwitchEventArgs e)
            {
                SessionSwitchReason r = e.Reason;
                ui.Post(delegate { HandleSessionSwitch(r); });
            };
            powerModeHandler = delegate(object s, PowerModeChangedEventArgs e)
            {
                PowerModes m = e.Mode;
                ui.Post(delegate { HandlePowerMode(m); });
            };
            sessionEndingHandler = delegate(object s, SessionEndingEventArgs e)
            {
                DiagLog.Event("session ending: " + e.Reason);
                DiagLog.Drain();
            };
            SystemEvents.SessionSwitch += sessionSwitchHandler;
            SystemEvents.PowerModeChanged += powerModeHandler;
            SystemEvents.SessionEnding += sessionEndingHandler;
            UiDispatcher.Run(PeriodicCheck);
            RefreshUi();

            // 12. autostart registration check
            if (!loopback)
            {
                ThreadPool.QueueUserWorkItem(delegate
                {
                    string reason = LogonStart.CheckRegistration();
                    DiagLog.Event("autostart: " + (reason ?? "ok"));
                    if (reason != null)
                    {
                        ui.Post(delegate
                        {
                            Balloon(5000, "로그인 시 자동 시작 확인 필요",
                                "자동 시작이 이 UsbKmHost.exe로 올바르게 등록되어 있지 않습니다 (" + reason +
                                ").\n트레이 메뉴 > 로그인 시 자동 시작 등록", ToolTipIcon.Warning);
                        });
                    }
                });
            }
        }

        // ---- tray -----------------------------------------------------------------

        private void BuildTray()
        {
            ContextMenuStrip menu = new ContextMenuStrip();
            statusLine = Item(string.Empty, null);
            statusLine.Enabled = false;
            menu.Items.Add(statusLine);

            stepItem = Item("다음 대상으로 전환  (" + hotkey.Text + ")", delegate { StepNext(); });
            menu.Items.Add(stepItem);
            for (int t = 0; t <= 3; t++)
            {
                int target = t;
                targetMenu[t] = Item(TargetName(t), delegate { SelectTarget(target); });
                menu.Items.Add(targetMenu[t]);
            }
            menu.Items.Add(new ToolStripSeparator());

            ToolStripMenuItem boot = Item("부트로더 진입 (펌웨어 업데이트)", null);
            boot.DropDownItems.Add(Item("MASTER", delegate { link.QueueFrame(FrameWriter.Empty(MsgType.MasterToBoot)); }));
            for (int n = 1; n <= 3; n++)
            {
                int slave = n;
                boot.DropDownItems.Add(Item(string.Format("SLAVE{0} (연결된 PC에서 업데이트)", n),
                    delegate { link.QueueFrame(FrameWriter.SlaveToBootFwd(slave)); }));
            }
            menu.Items.Add(boot);
            menu.Items.Add(new ToolStripSeparator());
            menu.Items.Add(Item("설정 파일 열기", delegate { AppEnv.OpenIniInNotepad(); }));
            menu.Items.Add(Item("로그인 시 자동 시작 등록 (관리자)", delegate { LogonStart.RegisterElevated(); }));
            menu.Items.Add(Item("종료", delegate { EndRole(RoleKind.None); }));

            tray = new NotifyIcon();
            tray.ContextMenuStrip = menu;
            tray.Icon = glyphOff;
            tray.Text = "UsbKmHost";
            tray.DoubleClick += delegate { UiDispatcher.Run(StepNext); };
            tray.Visible = true;
        }

        private void Balloon(int ms, string title, string text, ToolTipIcon icon)
        {
            if (tray != null && !shutDown)
            {
                tray.ShowBalloonTip(ms, title, text, icon);
            }
        }

        private static string TargetName(int t)
        {
            return t == 0 ? "PC A" : "SLAVE" + t;
        }

        // ---- event entry points from worker threads --------------------------------

        private void OnHotkeyFromHook()
        {
            ui.Post(StepNext);
        }

        private void OnStatusFromLink(StatusRecord s)
        {
            ui.Post(delegate { HandleStatus(s); });
        }

        // ---- switching (4.4) --------------------------------------------------------

        /// <summary>Why SLAVE n cannot be the target now, or null.</summary>
        private string RefusalText(int n)
        {
            if (!last.Online)
            {
                return "MASTER가 연결되어 있지 않습니다.";
            }
            if (!last.Heard(n))
            {
                return string.Format("SLAVE{0}와 연결되어 있지 않습니다 (UART).", n);
            }
            if (!last.Enumerated(n))
            {
                return string.Format("SLAVE{0}가 PC에 USB로 연결되어 있지 않습니다.", n);
            }
            if (slaveOnThisPc && !loopback)
            {
                return "SLAVE가 이 PC에 연결되어 있습니다. 제어할 PC에 연결하세요.";
            }
            return null;
        }

        private void RefreshSlaveOnThisPc()
        {
            slaveOnThisPc = DeviceScan.IsSlaveAttached();
        }

        private void StepNext()
        {
            if (shutDown)
            {
                return;
            }
            RefreshSlaveOnThisPc();
            for (int n = currentTarget + 1; n <= 3; n++)
            {
                if (RefusalText(n) == null)
                {
                    SelectTarget(n);
                    return;
                }
            }
            if (currentTarget != 0)
            {
                SelectTarget(0);
                return;
            }
            string reason = RefusalText(1);
            DiagLog.Event("switch refused: " + reason);
            Balloon(2000, "전환할 SLAVE 없음", reason ?? "준비된 SLAVE가 없습니다.", ToolTipIcon.Warning);
        }

        private void SelectTarget(int t)
        {
            if (shutDown)
            {
                return;
            }
            if (t == 0)
            {
                AdoptTarget(0); // take input back at once
                link.QueueFrame(FrameWriter.TargetSet(0));
                return;
            }
            RefreshSlaveOnThisPc();
            string reason = RefusalText(t);
            if (reason != null)
            {
                DiagLog.Event("switch refused: " + reason);
                Balloon(2000, TargetName(t) + "(으)로 전환할 수 없음", reason, ToolTipIcon.Warning);
                return;
            }
            DiagLog.Event("request " + TargetName(t));
            link.QueueFrame(FrameWriter.TargetSet(t));
            // Capture changes only when the MASTER confirms in a status record.
        }

        private void AdoptTarget(int t)
        {
            if (t > 0)
            {
                string reason = RefusalText(t);
                if (reason != null)
                {
                    DiagLog.Event("target {0} refused: {1}", TargetName(t), reason);
                    link.QueueFrame(FrameWriter.TargetSet(0));
                    Balloon(2000, "PC A 유지", reason, ToolTipIcon.Warning);
                    t = 0;
                }
            }
            if (t == currentTarget)
            {
                return;
            }
            if (t == 0)
            {
                capture.GoLocal();
            }
            else if (capture.IsRemote)
            {
                capture.ReAim();
            }
            else
            {
                capture.GoRemote();
            }
            currentTarget = t;
            DiagLog.Event("target -> " + TargetName(t));
            RefreshUi();
        }

        // ---- status handler (4.5) -----------------------------------------------------

        private void HandleStatus(StatusRecord s)
        {
            if (shutDown)
            {
                return;
            }
            last = s;
            if (DiagLog.VerboseEnabled)
            {
                DiagLog.Verbose(s.ToVerboseLine());
            }

            if (!s.Online)
            {
                reportedTarget = -1;
                AdoptTarget(0);
            }
            else if (s.ActiveTarget != reportedTarget)
            {
                int from = currentTarget;
                reportedTarget = s.ActiveTarget;
                if (s.Has(StatusRecord.FlagBySlavePc) && s.ActiveTarget == 0 && from != 0)
                {
                    DiagLog.Event("{0} PC asked for PC A", TargetName(from));
                    Balloon(1500, "PC A로 복귀", TargetName(from) + " PC에서 요청", ToolTipIcon.Info);
                }
                RefreshSlaveOnThisPc();
                AdoptTarget(s.ActiveTarget);
                if (s.Has(StatusRecord.FlagByButton) && currentTarget == s.ActiveTarget)
                {
                    Balloon(1500, "MASTER 버튼", TargetName(s.ActiveTarget) + " 제어", ToolTipIcon.Info);
                }
            }

            bool rejected = s.Has(StatusRecord.FlagRejected);
            if (rejected && !lastRejected)
            {
                Balloon(2000, "전환 거부", "선택한 SLAVE가 준비되지 않았습니다 (MASTER).", ToolTipIcon.Warning);
            }
            lastRejected = rejected;
            RefreshUi();
        }

        // ---- periodic check (4.6) -------------------------------------------------------

        private void PeriodicCheck()
        {
            if (shutDown)
            {
                return;
            }
            StatusRecord now = link.CurrentStatus();
            if (now.Online != last.Online)
            {
                DiagLog.Event("status resync: link connected=" + now.Online);
                HandleStatus(now);
            }

            bool before = slaveOnThisPc;
            RefreshSlaveOnThisPc();
            if (slaveOnThisPc != before)
            {
                DiagLog.Event("SLAVE on this PC: " + slaveOnThisPc);
                if (currentTarget != 0 && slaveOnThisPc && !loopback)
                {
                    SelectTarget(0);
                }
                RefreshUi();
            }
            else if (!last.Online)
            {
                RefreshUi();
            }

            if (AutoDetected && !loopback && !last.Online && slaveOnThisPc && link.OpenFailureText.Length == 0)
            {
                noMasterSeconds++;
                if (noMasterSeconds >= 5)
                {
                    DiagLog.Event("no MASTER, SLAVE on this PC - switching to SLAVE PC role");
                    EndRole(RoleKind.SlavePc);
                }
            }
            else
            {
                noMasterSeconds = 0;
            }
        }

        // ---- UI text (4.7) ----------------------------------------------------------------

        private void RefreshUi()
        {
            if (shutDown || tray == null)
            {
                return;
            }
            try
            {
                string state;
                Icon icon;
                if (!last.Online)
                {
                    icon = glyphOff;
                    state = link.OpenFailureText.StartsWith("in use", StringComparison.Ordinal)
                        ? "MASTER 사용 중 (다른 UsbKmHost/세션)"
                        : "MASTER 연결 안 됨";
                }
                else if (currentTarget == 0)
                {
                    icon = glyphLocal;
                    state = "PC A 사용 중";
                }
                else
                {
                    icon = glyphSlave[currentTarget];
                    state = TargetName(currentTarget) + " 제어 중";
                }

                string summary = string.Empty;
                if (last.Online)
                {
                    summary = string.Format(" | S1 {0}, S2 {1}, S3 {2}", SlaveWord(1), SlaveWord(2), SlaveWord(3));
                }

                statusLine.Text = state + summary;
                tray.Icon = icon;
                tray.Text = TrayText.Tooltip("UsbKmHost (PC A): " + state + summary);
                for (int t = 0; t <= 3; t++)
                {
                    targetMenu[t].Checked = t == currentTarget;
                    targetMenu[t].Enabled = t == 0 || (last.Online && last.IsReady(t));
                }
            }
            catch (Exception ex)
            {
                DiagLog.Event("ui update error: " + ex.Message);
            }
        }

        private string SlaveWord(int n)
        {
            string word = last.Enumerated(n) ? "정상" : "USB없음";
            return last.Heard(n) ? word : "끊김";
        }

        // ---- session and power (4.8) --------------------------------------------------------

        private void HandleSessionSwitch(SessionSwitchReason reason)
        {
            DiagLog.Event("session: " + reason);
            switch (reason)
            {
                case SessionSwitchReason.SessionLock:
                case SessionSwitchReason.SessionLogoff:
                case SessionSwitchReason.ConsoleDisconnect:
                case SessionSwitchReason.RemoteDisconnect:
                    capture.SessionLocked = true;
                    if (currentTarget != 0)
                    {
                        SelectTarget(0);
                    }
                    break;
                case SessionSwitchReason.SessionUnlock:
                case SessionSwitchReason.SessionLogon:
                case SessionSwitchReason.ConsoleConnect:
                case SessionSwitchReason.RemoteConnect:
                    capture.SessionLocked = false;
                    capture.ScheduleHookReinstall();
                    break;
            }
        }

        private void HandlePowerMode(PowerModes mode)
        {
            DiagLog.Event("power: " + mode);
            if (mode == PowerModes.Suspend && currentTarget != 0)
            {
                SelectTarget(0);
            }
            else if (mode == PowerModes.Resume)
            {
                capture.ScheduleHookReinstall();
            }
        }

        // ---- exit (4.9) ---------------------------------------------------------------------

        protected override void Shutdown()
        {
            DiagLog.Event("PC A role end");
            shutDown = true;

            timer.Stop();
            timer.Dispose();
            SystemEvents.SessionSwitch -= sessionSwitchHandler;
            SystemEvents.PowerModeChanged -= powerModeHandler;
            SystemEvents.SessionEnding -= sessionEndingHandler;
            capture.HotkeyHit -= OnHotkeyFromHook;
            link.StatusUpdated -= OnStatusFromLink;

            bool wasRemoteTarget = currentTarget != 0;
            if (wasRemoteTarget)
            {
                link.QueueFrame(FrameWriter.TargetSet(0));
            }
            capture.Stop(); // goes local first when remote, which queues ALL_UP

            // TARGET_SET [0] and ALL_UP are written synchronously before closing (open point 1).
            link.Shutdown(wasRemoteTarget);

            if (echo != null)
            {
                echo.Dispose();
                echo = null;
            }
            tray.Visible = false;
            tray.Dispose();
            iconSet.Dispose();
            ui.Dispose();
        }
    }
}
