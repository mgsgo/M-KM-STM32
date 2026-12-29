// SPDX-License-Identifier: MIT
// Copyright (c) 2026 mgsgo
//
// Turns key-down / key-up usages into HID boot keyboard and consumer reports
// (spec 08 section 6.4). Pure logic; frames are handed to a sink delegate.

using System.Collections.Generic;

namespace UsbKm.WinHost
{
    internal sealed class KeyboardReportState
    {
        public delegate void FrameSink(byte[] frame);

        private const int MaxKeys = 6;
        private const int Lang1 = 0x90;
        private const int Lang2 = 0x91;

        private byte modifiers;
        private readonly List<byte> keys = new List<byte>(MaxKeys);

        /// <summary>Usage of a non-modifier key as stored in the 6-key array.</summary>
        private static byte KeyCodeOf(int usage)
        {
            return unchecked((byte)usage);
        }
        private int consumerUsage;

        /// <summary>Forget everything (no report is produced).</summary>
        public void Reset()
        {
            modifiers = 0;
            keys.Clear();
            consumerUsage = 0;
        }

        public void OnKey(int usage, bool down, FrameSink sink)
        {
            if (usage == Lang1 || usage == Lang2)
            {
                // These keys have no break code: emit a press+release pulse on key-down.
                if (down)
                {
                    sink(FrameWriter.Keyboard(BuildReport(usage)));
                    sink(FrameWriter.Keyboard(BuildReport(0)));
                }
                return;
            }

            byte modsBefore = modifiers;
            int keysBefore = keys.Count;
            bool isModifierKey = usage >= 0xE0 && usage <= 0xE7;

            if (isModifierKey)
            {
                // 0xE0..0xE7 map to bits 0..7 of the modifier byte
                int mask = 1 << (usage & 0x07);
                modifiers = (byte)(down ? (modifiers | mask) : (modifiers & ~mask));
            }
            else if (!down)
            {
                keys.Remove(KeyCodeOf(usage));
            }
            else if (keys.Count < MaxKeys && keys.IndexOf(KeyCodeOf(usage)) < 0)
            {
                keys.Add(KeyCodeOf(usage));
            }
            else
            {
                return; // already down, or no free slot (6-key rollover)
            }

            if (modifiers != modsBefore || keys.Count != keysBefore)
            {
                sink(FrameWriter.Keyboard(BuildReport(0)));
            }
        }

        public void OnConsumer(int usage, bool down, FrameSink sink)
        {
            int value = down ? usage : 0;
            if (value != consumerUsage)
            {
                consumerUsage = value;
                sink(FrameWriter.ConsumerFrame(value));
            }
        }

        /// <summary>[modifiers, 0, keys..., extra in the next free slot, zero padding].</summary>
        private byte[] BuildReport(int extraUsage)
        {
            byte[] r = new byte[8];
            r[0] = modifiers;
            int slot = 2;
            for (int i = 0; i < keys.Count; i++)
            {
                r[slot++] = keys[i];
            }
            if (extraUsage != 0 && slot < 8)
            {
                r[slot] = (byte)extraUsage;
            }
            return r;
        }
    }
}
