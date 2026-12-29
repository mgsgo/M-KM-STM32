// SPDX-License-Identifier: MIT
// Copyright (c) 2026 mgsgo
//
// Tray icons drawn at run time (spec 08 section 3) and the UI-thread dispatcher.

using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Text;
using System.Windows.Forms;

namespace UsbKm.WinHost
{
    /// <summary>A set of 16x16 icons; every native icon handle is destroyed on Dispose.</summary>
    internal sealed class TrayIconSet : IDisposable
    {
        private readonly List<Icon> icons = new List<Icon>();
        private readonly bool square;

        public TrayIconSet(bool square)
        {
            this.square = square;
        }

        public Icon Paint(Color color, string text)
        {
            using (Bitmap canvas = new Bitmap(16, 16))
            {
                using (Graphics g = Graphics.FromImage(canvas))
                using (SolidBrush fill = new SolidBrush(color))
                using (Font font = new Font("Segoe UI", 8f, FontStyle.Bold, GraphicsUnit.Pixel))
                using (StringFormat center = new StringFormat())
                {
                    g.SmoothingMode = SmoothingMode.AntiAlias;
                    g.TextRenderingHint = TextRenderingHint.AntiAliasGridFit;
                    g.Clear(Color.Transparent);
                    if (square)
                    {
                        g.FillRectangle(fill, 1, 1, 14, 14);
                    }
                    else
                    {
                        g.FillEllipse(fill, 0, 0, 15, 15);
                    }
                    center.Alignment = StringAlignment.Center;
                    center.LineAlignment = StringAlignment.Center;
                    g.DrawString(text, font, Brushes.White, new RectangleF(0, 0, 16, 16), center);
                }
                IntPtr h = canvas.GetHicon();
                Icon icon = Icon.FromHandle(h);
                icons.Add(icon);
                return icon;
            }
        }

        public void Dispose()
        {
            foreach (Icon i in icons)
            {
                IntPtr h = i.Handle;
                i.Dispose();
                WinApi.DestroyIcon(h);
            }
            icons.Clear();
        }
    }

    /// <summary>WinForms timer that runs its work through the UI dispatcher wrapper.</summary>
    internal static class UiTimer
    {
        public static System.Windows.Forms.Timer Every(int periodMs, Action work)
        {
            System.Windows.Forms.Timer uiTimer = new System.Windows.Forms.Timer { Interval = periodMs };
            uiTimer.Tick += (o, ea) => UiDispatcher.Run(work);
            uiTimer.Start();
            return uiTimer;
        }
    }

    internal static class TrayText
    {
        /// <summary>NotifyIcon tooltips are limited to 63 characters.</summary>
        public static string Tooltip(string text)
        {
            if (text == null)
            {
                return string.Empty;
            }
            return text.Length > 63 ? text.Substring(0, 63) : text;
        }
    }

    /// <summary>
    /// Marshals work onto the UI thread through a control whose window handle exists before
    /// any worker starts, so a posted callback can never run on a thread-pool thread.
    /// Every callback is wrapped so that an exception is logged instead of ending the program.
    /// </summary>
    internal sealed class UiDispatcher : IDisposable
    {
        private readonly Control marshal;

        public UiDispatcher()
        {
            marshal = new Control();
            marshal.CreateControl();
            IntPtr forceHandle = marshal.Handle;
            if (forceHandle == IntPtr.Zero)
            {
                throw new InvalidOperationException("UI marshalling window could not be created");
            }
        }

        public void Post(Action action)
        {
            if (marshal.IsDisposed)
            {
                return;
            }
            try
            {
                marshal.BeginInvoke((MethodInvoker)delegate { Run(action); });
            }
            catch (InvalidOperationException)
            {
                // The window is gone during shutdown; nothing left to update.
            }
        }

        public static void Run(Action action)
        {
            try
            {
                action();
            }
            catch (Exception ex)
            {
                DiagLog.Event("ui callback error: " + ex);
            }
        }

        public void Dispose()
        {
            marshal.Dispose();
        }
    }
}
