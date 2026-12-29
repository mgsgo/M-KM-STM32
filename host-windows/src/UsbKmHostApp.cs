// SPDX-License-Identifier: MIT
// Copyright (c) 2026 mgsgo
//
// UsbKmHost.exe entry point (spec 08 section 1): logging, single instance,
// autostart commands, role selection and the role loop.

using System;
using System.Diagnostics;
using System.Security.Principal;
using System.Threading;
using System.Windows.Forms;

namespace UsbKm.WinHost
{
    internal static class UsbKmHostApp
    {
        private const string MutexName = "UsbKmHost.SingleInstance";

        [STAThread]
        private static int Main(string[] args)
        {
            try
            {
                WinApi.SetProcessDPIAware();
            }
            catch (Exception)
            {
            }

            AppEnv.Init(args);
            DiagLog.Begin(AppEnv.ExeDirectory, AppEnv.VerboseLog);

            AppDomain.CurrentDomain.UnhandledException += delegate(object s, UnhandledExceptionEventArgs e)
            {
                DiagLog.Event("CRASH (unhandled): " + e.ExceptionObject);
                DiagLog.Drain();
            };
            Application.SetUnhandledExceptionMode(UnhandledExceptionMode.CatchException);
            Application.ThreadException += delegate(object s, ThreadExceptionEventArgs e)
            {
                DiagLog.Event("CRASH (unhandled): " + e.Exception);
                DiagLog.Drain();
            };

            int pid = Process.GetCurrentProcess().Id;
            DiagLog.Event("---- UsbKmHost start pid={0} session={1} elevated={2} args={3}",
                pid, Process.GetCurrentProcess().SessionId, IsElevated(), string.Join(" ", AppEnv.RawArgs));

            int exitStatus = 0;
            if (AppEnv.RawArgs.Length > 0)
            {
                string first = AppEnv.Normalize(AppEnv.RawArgs[0]);
                if (first == "install" || first == "uninstall")
                {
                    try
                    {
                        exitStatus = first == "install"
                            ? LogonStart.CreateTask(AppEnv.RawArgs.Length > 1 ? AppEnv.RawArgs[1] : null)
                            : LogonStart.DeleteTask();
                    }
                    catch (Exception ex)
                    {
                        DiagLog.Event("fatal: " + ex);
                        exitStatus = -1;
                    }
                    DiagLog.Event("---- UsbKmHost end pid={0}", pid);
                    DiagLog.Drain();
                    return exitStatus;
                }
            }

            Mutex mutex = new Mutex(false, MutexName);
            if (!TakeInstance(mutex))
            {
                DiagLog.Event("another instance is running - exit");
                if (!AppEnv.StartedAtLogon)
                {
                    MessageBox.Show("UsbKmHost가 이미 실행 중입니다.\n트레이 아이콘 메뉴에서 종료한 뒤 다시 실행하세요.",
                        "UsbKmHost", MessageBoxButtons.OK, MessageBoxIcon.Information,
                        MessageBoxDefaultButton.Button1, MessageBoxOptions.DefaultDesktopOnly);
                }
                DiagLog.Drain();
                mutex.Dispose();
                return 0;
            }

            try
            {
                Application.EnableVisualStyles();
                Application.SetCompatibleTextRenderingDefault(false);
                Settings settings = Settings.FromIni();

                bool auto = false;
                RoleKind role;
                if (AppEnv.LoopbackMode || settings.RoleChoice == "host")
                {
                    role = RoleKind.PcA;
                }
                else if (settings.RoleChoice == "slave")
                {
                    role = RoleKind.SlavePc;
                }
                else
                {
                    auto = true;
                    role = RoleBase.DetectRole();
                }

                while (role != RoleKind.None)
                {
                    RoleBase current = CreateRole(role, auto, settings);
                    Application.Run(current);
                    role = current.FollowUp;
                    current.Dispose();
                }
            }
            catch (Exception ex)
            {
                DiagLog.Event("fatal: " + ex);
                DiagLog.Drain();
                MessageBox.Show("UsbKmHost 오류: " + ex.Message, "UsbKmHost", MessageBoxButtons.OK, MessageBoxIcon.Error);
                exitStatus = 1;
            }
            finally
            {
                try
                {
                    mutex.ReleaseMutex();
                }
                catch (Exception)
                {
                }
                mutex.Dispose();
                DiagLog.Event("---- UsbKmHost end pid={0}", pid);
                DiagLog.Drain();
            }
            return exitStatus;
        }

        /// <summary>Waits up to 5 s for the single-instance mutex; an abandoned one counts as taken.</summary>
        private static bool TakeInstance(Mutex instance)
        {
            try
            {
                return instance.WaitOne(5000);
            }
            catch (AbandonedMutexException)
            {
                return true;
            }
        }

        private static RoleBase CreateRole(RoleKind kind, bool auto, Settings settings)
        {
            switch (kind)
            {
                case RoleKind.PcA:
                    return new PcARole(auto, settings);
                case RoleKind.SlavePc:
                    return new SlavePcRole(auto, settings);
                default:
                    return new WaitingRole(auto);
            }
        }

        private static bool IsElevated()
        {
            try
            {
                using (WindowsIdentity id = WindowsIdentity.GetCurrent())
                {
                    return new WindowsPrincipal(id).IsInRole(WindowsBuiltInRole.Administrator);
                }
            }
            catch (Exception)
            {
                return false;
            }
        }
    }
}
