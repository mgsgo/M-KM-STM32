// SPDX-License-Identifier: MIT
// Copyright (c) 2026 mgsgo
//
// Hotkey text such as "Ctrl+Alt+F12" (spec 08 sections 4.3 and 8.5).

using System;
using System.Windows.Forms;

namespace UsbKm.WinHost
{
    internal sealed class HotkeySpec
    {
        public const string DefaultText = "Ctrl+Alt+F12";

        public bool Ctrl;
        public bool Alt;
        public bool Shift;
        public bool Win;
        public int VirtualKey;
        public string Text;

        public static HotkeySpec CreateDefault()
        {
            HotkeySpec h = new HotkeySpec();
            h.Ctrl = true;
            h.Alt = true;
            h.VirtualKey = 0x7B; // VK_F12
            h.Text = DefaultText;
            return h;
        }

        /// <summary>
        /// Parses the text. Returns null when no key part was present (caller keeps its
        /// previous setting). Throws FormatException for a part that is not a key name.
        /// </summary>
        public static HotkeySpec Parse(string text)
        {
            if (text == null)
            {
                text = string.Empty;
            }
            HotkeySpec h = new HotkeySpec();
            h.Text = text.Trim();
            bool keyFound = false;
            string[] parts = text.Split('+');
            foreach (string raw in parts)
            {
                string part = raw.Trim();
                string lower = part.ToLowerInvariant();
                if (lower == "ctrl" || lower == "control")
                {
                    h.Ctrl = true;
                }
                else if (lower == "alt")
                {
                    h.Alt = true;
                }
                else if (lower == "shift")
                {
                    h.Shift = true;
                }
                else if (lower == "win")
                {
                    h.Win = true;
                }
                else
                {
                    h.VirtualKey = KeyNameToVk(part);
                    keyFound = true;
                }
            }
            return keyFound ? h : null;
        }

        /// <summary>A System.Windows.Forms.Keys member name (case-insensitive) to its VK code.</summary>
        private static int KeyNameToVk(string name)
        {
            if (name.Length == 0 || char.IsDigit(name[0]) || name[0] == '-' || name.IndexOf(',') >= 0)
            {
                // Enum.Parse would accept numbers and comma lists; only names are valid here.
                throw new FormatException(string.Format("unknown key name '{0}'", name));
            }
            Keys k;
            try
            {
                k = (Keys)Enum.Parse(typeof(Keys), name, true);
            }
            catch (ArgumentException)
            {
                throw new FormatException(string.Format("unknown key name '{0}'", name));
            }
            int vk = (int)(k & Keys.KeyCode);
            if (vk == 0 || (k & ~Keys.KeyCode) != 0)
            {
                throw new FormatException(string.Format("'{0}' is not a key", name));
            }
            return vk;
        }

        /// <summary>RegisterHotKey modifier bits, MOD_NOREPEAT always set.</summary>
        public int RegisterModifiers()
        {
            int m = 0x4000;
            if (Alt) m |= 0x1;
            if (Ctrl) m |= 0x2;
            if (Shift) m |= 0x4;
            if (Win) m |= 0x8;
            return m;
        }
    }
}
