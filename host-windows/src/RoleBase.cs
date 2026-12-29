// SPDX-License-Identifier: MIT
// Copyright (c) 2026 mgsgo
//
// Common base of the three tray roles. Each role is a WinForms ApplicationContext;
// when it ends it may name the role that the same process should run next.

using System;
using System.Windows.Forms;

namespace UsbKm.WinHost
{
    internal enum RoleKind
    {
        None,
        PcA,
        SlavePc,
        Waiting,
    }

    internal abstract class RoleBase : ApplicationContext
    {
        private bool ended;

        protected RoleBase(bool autoDetected)
        {
            AutoDetected = autoDetected;
            FollowUp = RoleKind.None;
        }

        /// <summary>True when the role came from automatic detection (Role=auto).</summary>
        public bool AutoDetected { get; private set; }

        /// <summary>The role to start after this one, or None to leave the program.</summary>
        public RoleKind FollowUp { get; private set; }

        /// <summary>Tear down the role's resources. Called exactly once.</summary>
        protected abstract void Shutdown();

        protected void EndRole(RoleKind next)
        {
            if (ended)
            {
                return;
            }
            ended = true;
            FollowUp = next;
            try
            {
                Shutdown();
            }
            catch (Exception ex)
            {
                DiagLog.Event("role shutdown error: " + ex);
            }
            ExitThread();
        }

        protected static ToolStripMenuItem Item(string text, EventHandler onClick)
        {
            ToolStripMenuItem i = new ToolStripMenuItem(text);
            if (onClick != null)
            {
                i.Click += onClick;
            }
            return i;
        }

        /// <summary>Role detection of spec 08 section 1 item 8 (auto part).</summary>
        public static RoleKind DetectRole()
        {
            if (DeviceScan.IsMasterAttached())
            {
                return RoleKind.PcA;
            }
            if (DeviceScan.IsSlaveAttached())
            {
                return RoleKind.SlavePc;
            }
            return RoleKind.Waiting;
        }
    }
}
