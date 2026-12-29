// SPDX-License-Identifier: MIT
// Copyright (c) 2026 mgsgo
//
// Start at logon (spec 08 section 9):
//   scheduled task "UsbKmHost" (PC A role, created elevated with /install)
//   per-user Run value "UsbKmHost" (SLAVE PC role, no admin needed)

using System;
using System.ComponentModel;
using System.Diagnostics;
using System.IO;
using System.Net;
using System.Security;
using System.Security.Principal;
using System.Text;
using System.Windows.Forms;
using Microsoft.Win32;

namespace UsbKm.WinHost
{
    internal static class LogonStart
    {
        public const string ScheduledTaskName = "UsbKmHost";
        public const string RunValueName = "UsbKmHost";
        private const string RunKeyPath = @"Software\Microsoft\Windows\CurrentVersion\Run";

        public static string CurrentUserName()
        {
            using (WindowsIdentity id = WindowsIdentity.GetCurrent())
            {
                return id.Name;
            }
        }

        // ---- schtasks ---------------------------------------------------------------

        private static int InvokeSchtasks(string arguments, out string output)
        {
            ProcessStartInfo startInfo = new ProcessStartInfo("schtasks.exe", arguments);
            startInfo.UseShellExecute = false;
            startInfo.CreateNoWindow = true;
            startInfo.WindowStyle = ProcessWindowStyle.Hidden;
            startInfo.RedirectStandardOutput = true;
            startInfo.RedirectStandardError = true;
            StringBuilder text = new StringBuilder();
            DataReceivedEventHandler collect = delegate(object s, DataReceivedEventArgs e)
            {
                if (e.Data != null)
                {
                    lock (text)
                    {
                        text.AppendLine(e.Data);
                    }
                }
            };
            using (Process p = new Process())
            {
                p.StartInfo = startInfo;
                p.OutputDataReceived += collect;
                p.ErrorDataReceived += collect;
                p.Start();
                p.BeginOutputReadLine();
                p.BeginErrorReadLine();
                if (!p.WaitForExit(10000))
                {
                    try
                    {
                        p.Kill();
                    }
                    catch (Exception)
                    {
                    }
                    lock (text)
                    {
                        output = text.ToString() + "(timeout)";
                    }
                    return -1;
                }
                p.WaitForExit(); // drains the asynchronous readers
                lock (text)
                {
                    output = text.ToString();
                }
                return p.ExitCode;
            }
        }

        public static bool HasScheduledTask()
        {
            try
            {
                string unused;
                return InvokeSchtasks("/Query /TN \"" + ScheduledTaskName + "\"", out unused) == 0;
            }
            catch (Exception)
            {
                return false;
            }
        }

        private static string Xml(string s)
        {
            return SecurityElement.Escape(s ?? string.Empty);
        }

        private static string BuildTaskXml(string user)
        {
            StringBuilder x = new StringBuilder();
            x.AppendLine("<?xml version=\"1.0\" encoding=\"UTF-16\"?>");
            x.AppendLine("<Task version=\"1.2\" xmlns=\"http://schemas.microsoft.com/windows/2004/02/mit/task\">");
            x.AppendLine("  <RegistrationInfo>");
            x.AppendLine("    <Description>" + Xml("USB-KM: UsbKmHost tray program") + "</Description>");
            x.AppendLine("  </RegistrationInfo>");
            x.AppendLine("  <Triggers>");
            x.AppendLine("    <LogonTrigger>");
            x.AppendLine("      <Enabled>true</Enabled>");
            x.AppendLine("      <UserId>" + Xml(user) + "</UserId>");
            x.AppendLine("      <Delay>PT3S</Delay>");
            x.AppendLine("    </LogonTrigger>");
            x.AppendLine("  </Triggers>");
            x.AppendLine("  <Principals>");
            x.AppendLine("    <Principal id=\"Author\">");
            x.AppendLine("      <UserId>" + Xml(user) + "</UserId>");
            x.AppendLine("      <LogonType>InteractiveToken</LogonType>");
            x.AppendLine("      <RunLevel>HighestAvailable</RunLevel>");
            x.AppendLine("    </Principal>");
            x.AppendLine("  </Principals>");
            x.AppendLine("  <Settings>");
            x.AppendLine("    <MultipleInstancesPolicy>IgnoreNew</MultipleInstancesPolicy>");
            x.AppendLine("    <DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries>");
            x.AppendLine("    <StopIfGoingOnBatteries>false</StopIfGoingOnBatteries>");
            x.AppendLine("    <AllowHardTerminate>true</AllowHardTerminate>");
            x.AppendLine("    <StartWhenAvailable>false</StartWhenAvailable>");
            x.AppendLine("    <RunOnlyIfNetworkAvailable>false</RunOnlyIfNetworkAvailable>");
            x.AppendLine("    <IdleSettings>");
            x.AppendLine("      <StopOnIdleEnd>false</StopOnIdleEnd>");
            x.AppendLine("      <RestartOnIdle>false</RestartOnIdle>");
            x.AppendLine("    </IdleSettings>");
            x.AppendLine("    <AllowStartOnDemand>true</AllowStartOnDemand>");
            x.AppendLine("    <Enabled>true</Enabled>");
            x.AppendLine("    <Hidden>false</Hidden>");
            x.AppendLine("    <RunOnlyIfIdle>false</RunOnlyIfIdle>");
            x.AppendLine("    <WakeToRun>false</WakeToRun>");
            x.AppendLine("    <ExecutionTimeLimit>PT0S</ExecutionTimeLimit>");
            x.AppendLine("    <Priority>4</Priority>");
            x.AppendLine("  </Settings>");
            x.AppendLine("  <Actions Context=\"Author\">");
            x.AppendLine("    <Exec>");
            x.AppendLine("      <Command>" + Xml(AppEnv.ExePath) + "</Command>");
            x.AppendLine("      <Arguments>/autostart</Arguments>");
            x.AppendLine("      <WorkingDirectory>" + Xml(AppEnv.ExeDirectory) + "</WorkingDirectory>");
            x.AppendLine("    </Exec>");
            x.AppendLine("  </Actions>");
            x.AppendLine("</Task>");
            return x.ToString();
        }

        /// <summary>/install [DOMAIN\user]. Returns the schtasks exit code.</summary>
        public static int CreateTask(string user)
        {
            if (string.IsNullOrEmpty(user))
            {
                user = CurrentUserName();
            }
            string xmlPath = Path.Combine(Path.GetTempPath(), "UsbKmHost-task.xml");
            int code;
            string output;
            try
            {
                File.WriteAllText(xmlPath, BuildTaskXml(user), new UnicodeEncoding(false, true));
                code = InvokeSchtasks("/Create /TN \"" + ScheduledTaskName + "\" /XML \"" + xmlPath + "\" /F", out output);
            }
            catch (Exception ex)
            {
                code = -1;
                output = ex.Message;
            }
            finally
            {
                try
                {
                    File.Delete(xmlPath);
                }
                catch (Exception)
                {
                }
            }
            if (code == 0)
            {
                // The task replaces the per-user Run value; disabling never shows a
                // message box and writes "autostart user Run: False" (spec 08 9.3).
                SetRunEntry(false);
            }
            DiagLog.Event("autostart install ({0}): exit {1} {2}", user, code, output.Trim());
            DiagLog.Drain();
            if (code == 0)
            {
                MessageBox.Show("로그인 시 자동 시작을 등록했습니다.\n" + AppEnv.ExePath, "UsbKmHost",
                    MessageBoxButtons.OK, MessageBoxIcon.Information);
            }
            else
            {
                MessageBox.Show("실패 (관리자 권한 필요):\n" + output, "UsbKmHost",
                    MessageBoxButtons.OK, MessageBoxIcon.Error);
            }
            return code;
        }

        /// <summary>/uninstall. Returns the schtasks exit code.</summary>
        public static int DeleteTask()
        {
            string user = CurrentUserName();
            int code;
            string output;
            try
            {
                code = InvokeSchtasks("/Delete /TN \"" + ScheduledTaskName + "\" /F", out output);
            }
            catch (Exception ex)
            {
                code = -1;
                output = ex.Message;
            }
            DiagLog.Event("autostart uninstall ({0}): exit {1} {2}", user, code, output.Trim());
            DiagLog.Drain();
            if (code == 0)
            {
                MessageBox.Show("로그인 시 자동 시작을 해제했습니다.", "UsbKmHost",
                    MessageBoxButtons.OK, MessageBoxIcon.Information);
            }
            else
            {
                MessageBox.Show("실패 (관리자 권한 필요):\n" + output, "UsbKmHost",
                    MessageBoxButtons.OK, MessageBoxIcon.Error);
            }
            return code;
        }

        /// <summary>Tray menu: start this exe elevated with /install "DOMAIN\user".</summary>
        public static void RegisterElevated()
        {
            try
            {
                ProcessStartInfo startInfo = new ProcessStartInfo(AppEnv.ExePath, "/install \"" + CurrentUserName() + "\"");
                startInfo.UseShellExecute = true;
                startInfo.Verb = "runas";
                startInfo.WorkingDirectory = AppEnv.ExeDirectory;
                Process.Start(startInfo);
            }
            catch (Exception ex) // Win32Exception when the UAC prompt is declined
            {
                DiagLog.Event("autostart install cancelled: " + ex.Message);
            }
        }

        /// <summary>Registration check at PC A role start. Returns null when OK, else the reason.</summary>
        public static string CheckRegistration()
        {
            try
            {
                string xml;
                if (InvokeSchtasks("/Query /TN \"" + ScheduledTaskName + "\" /XML ONE", out xml) != 0)
                {
                    return "not registered";
                }
                int a = xml.IndexOf("<Command>", StringComparison.OrdinalIgnoreCase);
                int b = a < 0 ? -1 : xml.IndexOf("</Command>", a, StringComparison.OrdinalIgnoreCase);
                if (a < 0 || b < 0)
                {
                    return "unreadable task";
                }
                string command = WebUtility.HtmlDecode(xml.Substring(a + 9, b - a - 9)).Trim().Trim('"');
                string full;
                try
                {
                    full = Path.GetFullPath(Environment.ExpandEnvironmentVariables(command));
                }
                catch (Exception)
                {
                    full = command;
                }
                if (!string.Equals(full, AppEnv.ExePath, StringComparison.OrdinalIgnoreCase))
                {
                    return "points to " + command;
                }
                bool unlimited = xml.IndexOf("<ExecutionTimeLimit>PT0S</ExecutionTimeLimit>", StringComparison.Ordinal) >= 0;
                bool withSwitch = xml.IndexOf("/autostart", StringComparison.OrdinalIgnoreCase) >= 0;
                return unlimited && withSwitch ? null : "old task settings";
            }
            catch (Exception failure)
            {
                return "check failed: " + failure.Message;
            }
        }

        // ---- per-user Run value ----------------------------------------------------

        public static bool RunEntryExists()
        {
            try
            {
                using (RegistryKey k = Registry.CurrentUser.OpenSubKey(RunKeyPath, false))
                {
                    return k != null && k.GetValue(RunValueName) != null;
                }
            }
            catch (Exception)
            {
                return false;
            }
        }

        /// <summary>SLAVE PC menu toggle.</summary>
        public static void SetRunEntry(bool enable)
        {
            if (enable && HasScheduledTask())
            {
                MessageBox.Show("이미 작업 스케줄러(관리자 등록)로 로그인 시 자동 시작됩니다.", "UsbKmHost",
                    MessageBoxButtons.OK, MessageBoxIcon.Information);
                return;
            }
            try
            {
                WriteRunEntry(enable);
                DiagLog.Event("autostart user Run: " + enable);
            }
            catch (Exception ex)
            {
                DiagLog.Event("autostart user Run failed: " + ex.Message);
            }
        }

        private static void WriteRunEntry(bool enable)
        {
            using (RegistryKey k = Registry.CurrentUser.CreateSubKey(RunKeyPath))
            {
                if (enable)
                {
                    k.SetValue(RunValueName, "\"" + AppEnv.ExePath + "\" /autostart", RegistryValueKind.String);
                }
                else
                {
                    k.DeleteValue(RunValueName, false);
                }
            }
        }
    }
}
