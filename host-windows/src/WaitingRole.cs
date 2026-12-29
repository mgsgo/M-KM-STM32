// SPDX-License-Identifier: MIT
// Copyright (c) 2026 mgsgo
//
// Waiting role (spec 08 section 8.8): no board attached yet. Re-runs role
// detection every 2 s and hands over to the detected role.

using System;
using System.Drawing;
using System.Windows.Forms;

namespace UsbKm.WinHost
{
    internal sealed class WaitingRole : RoleBase
    {
        private readonly TrayIconSet iconSet = new TrayIconSet(false);
        private readonly NotifyIcon tray;
        private readonly System.Windows.Forms.Timer timer;

        public WaitingRole(bool autoDetected)
            : base(autoDetected)
        {
            Icon icon = iconSet.Paint(Color.Gray, "?");

            ContextMenuStrip menu = new ContextMenuStrip();
            ToolStripMenuItem info = Item("보드 없음: MASTER 또는 SLAVE를 연결하세요", null);
            info.Enabled = false;
            menu.Items.Add(info);
            menu.Items.Add(Item("설정 파일 열기", delegate { AppEnv.OpenIniInNotepad(); }));
            menu.Items.Add(new ToolStripSeparator());
            menu.Items.Add(Item("종료", delegate { EndRole(RoleKind.None); }));

            tray = new NotifyIcon();
            tray.ContextMenuStrip = menu;
            tray.Icon = icon;
            tray.Text = TrayText.Tooltip("UsbKmHost: MASTER/SLAVE 연결 대기");
            tray.Visible = true;

            DiagLog.Event("role: waiting for a MASTER or SLAVE board");

            timer = UiTimer.Every(2000, CheckBoards);
        }

        private void CheckBoards()
        {
            RoleKind found = DetectRole();
            if (found != RoleKind.Waiting)
            {
                EndRole(found);
            }
        }

        protected override void Shutdown()
        {
            tray.Visible = false;
            tray.Dispose();
            using (timer)
            {
                timer.Stop();
            }
            iconSet.Dispose();
        }
    }
}
