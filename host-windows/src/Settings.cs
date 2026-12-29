// SPDX-License-Identifier: MIT
// Copyright (c) 2026 mgsgo
//
// Command line switches, file locations and UsbKmHost.ini (spec 08 sections 1 and 2).

using System;
using System.Diagnostics;
using System.IO;
using System.Reflection;
using System.Text;

namespace UsbKm.WinHost
{
    /// <summary>Process-wide facts decided at start-up.</summary>
    internal static class AppEnv
    {
        public static string ExePath;
        public static string ExeDirectory;
        public static string IniPath;
        public static string[] RawArgs = new string[0];
        public static bool VerboseLog;
        public static bool LoopbackMode;
        public static bool StartedAtLogon;

        public static void Init(string[] args)
        {
            ExePath = Path.GetFullPath(Assembly.GetExecutingAssembly().Location);
            ExeDirectory = Path.GetDirectoryName(ExePath);
            IniPath = Path.Combine(ExeDirectory, "UsbKmHost.ini");
            RawArgs = args ?? new string[0];
            VerboseLog = HasSwitch("log");
            LoopbackMode = HasSwitch("looptest");
            StartedAtLogon = HasSwitch("autostart");
        }

        /// <summary>Argument text with leading '/' and '-' removed, lower-cased.</summary>
        public static string Normalize(string arg)
        {
            return (arg ?? string.Empty).TrimStart('/', '-').ToLowerInvariant();
        }

        public static bool HasSwitch(string name)
        {
            foreach (string a in RawArgs)
            {
                if (Normalize(a) == name)
                {
                    return true;
                }
            }
            return false;
        }

        public static void OpenIniInNotepad()
        {
            try
            {
                Settings.EnsureIniExists();
                ProcessStartInfo editor = new ProcessStartInfo("notepad.exe");
                editor.Arguments = "\"" + IniPath + "\"";
                Process.Start(editor);
            }
            catch (Exception failure)
            {
                DiagLog.Event("open settings failed: " + failure.Message);
            }
        }
    }

    internal sealed class Settings
    {
        public string HotkeyCombo = HotkeySpec.DefaultText;
        public string RoleChoice = "auto";

        private static readonly string[] DefaultLines =
        {
            "; UsbKmHost 설정 파일. 값을 바꾼 뒤에는 UsbKmHost를 다시 시작해야 적용됩니다.",
            "; 단축키 형식: Ctrl / Alt / Shift / Win 과 키 이름을 + 로 연결합니다 (예: Ctrl+Alt+F12).",
            "; PC A 역할: 누를 때마다 PC A -> SLAVE1 -> SLAVE2 -> SLAVE3 -> PC A 순서로 전환합니다 (준비된 SLAVE만).",
            "; SLAVE PC 역할: 그 PC의 자체 키보드로 누르면 'PC A로 돌아가기'를 요청합니다.",
            "Hotkey=" + HotkeySpec.DefaultText,
            "; 역할: auto = 연결된 보드로 결정 (MASTER가 있으면 PC A, SLAVE가 있으면 SLAVE PC)",
            ";       host = 항상 PC A 역할, slave = 항상 SLAVE PC 역할",
            "Role=auto",
        };

        public static void EnsureIniExists()
        {
            if (File.Exists(AppEnv.IniPath))
            {
                return;
            }
            string text = string.Join("\r\n", DefaultLines) + "\r\n";
            File.WriteAllText(AppEnv.IniPath, text, new UTF8Encoding(false));
        }

        public static Settings FromIni()
        {
            Settings s = new Settings();
            try
            {
                EnsureIniExists();
                foreach (string entry in File.ReadAllLines(AppEnv.IniPath, Encoding.UTF8))
                {
                    // "Key=value"; ';' starts a comment line; unknown keys are ignored.
                    string item = entry.Trim();
                    int eq = item.IndexOf('=');
                    if (item.Length == 0 || item[0] == ';' || eq <= 0)
                    {
                        continue;
                    }
                    string key = item.Substring(0, eq);
                    string val = item.Substring(eq + 1).Trim();
                    if (string.Equals(key, "Hotkey", StringComparison.OrdinalIgnoreCase))
                    {
                        s.HotkeyCombo = val;
                    }
                    else if (string.Equals(key, "Role", StringComparison.OrdinalIgnoreCase))
                    {
                        s.RoleChoice = val.ToLowerInvariant();
                    }
                }
            }
            catch (Exception ex)
            {
                DiagLog.Event("config error: " + ex.Message);
            }
            return s;
        }
    }
}
