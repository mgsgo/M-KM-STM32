// SPDX-License-Identifier: MIT
// Copyright (c) 2026 mgsgo
//
// Wire protocol used between the PC A host program and the MASTER board
// (spec 04). Everything in this file is free of WinForms so that the
// stand-alone protocol test can compile it directly.

using System;
using System.Globalization;
using System.Text;

namespace UsbKm.WinHost
{
    /// <summary>Message type numbers (spec 04 section 3).</summary>
    internal static class MsgType
    {
        public const byte KbdReport = 0x01;
        public const byte MouseReport = 0x02;
        public const byte AllUp = 0x03;
        public const byte LinkBeat = 0x04;
        public const byte ConsumerReport = 0x05;
        public const byte StatusPoll = 0x10;
        public const byte MasterToBoot = 0x11;
        public const byte SlaveToBootFwd = 0x12;
        public const byte TargetSet = 0x13;
        public const byte SlaveToBoot = 0x20;
        public const byte SlaveReport = 0x81;
        public const byte MasterReport = 0x82;
        public const byte BackToPcA = 0x83;
    }

    /// <summary>CRC-8, polynomial 0x07, init 0, MSB first, no reflection, no final XOR.</summary>
    internal static class FrameCrc
    {
        private static readonly byte[] lookup = BuildLookup();

        private static byte[] BuildLookup()
        {
            byte[] t = new byte[256];
            for (int i = 0; i < 256; i++)
            {
                int v = i;
                for (int bit = 0; bit < 8; bit++)
                {
                    v = ((v & 0x80) != 0) ? ((v << 1) ^ 0x07) : (v << 1);
                }
                t[i] = (byte)(v & 0xFF);
            }
            return t;
        }

        /// <summary>Exposes the table so the test can compare it with spec 11.</summary>
        public static byte TableEntry(int index)
        {
            return lookup[index & 0xFF];
        }

        public static byte Step(byte crc, byte b)
        {
            return lookup[(crc ^ b) & 0xFF];
        }

        public static byte Compute(byte[] data, int offset, int count)
        {
            byte crc = 0;
            for (int i = 0; i < count; i++)
            {
                crc = Step(crc, data[offset + i]);
            }
            return crc;
        }
    }

    /// <summary>Builds complete frames: START, TYPE, LEN, PAYLOAD, CRC.</summary>
    internal static class FrameWriter
    {
        public const byte Sof = 0xA5;
        public const int PayloadLimit = 16;

        public static byte[] Build(byte type, byte[] payload)
        {
            // a sender never emits LEN > 16: longer payloads are cut
            int count = payload == null ? 0 : Math.Min(payload.Length, PayloadLimit);
            byte[] frame = new byte[count + 4];
            if (count > 0)
            {
                Buffer.BlockCopy(payload, 0, frame, 3, count);
            }
            frame[2] = (byte)count;
            frame[1] = type;
            frame[0] = Sof;
            frame[frame.Length - 1] = FrameCrc.Compute(frame, 1, count + 2);
            return frame;
        }

        public static byte[] Empty(byte type)
        {
            return Build(type, null);
        }

        public static byte[] TargetSet(int target)
        {
            return Build(MsgType.TargetSet, new byte[] { (byte)target });
        }

        public static byte[] SlaveToBootFwd(int slave)
        {
            return Build(MsgType.SlaveToBootFwd, new byte[] { (byte)slave });
        }

        public static byte[] Keyboard(byte[] report8)
        {
            return Build(MsgType.KbdReport, report8);
        }

        public static byte[] ConsumerFrame(int usage)
        {
            byte[] body = new byte[2];
            PutLe16(body, 0, usage);
            return Build(MsgType.ConsumerReport, body);
        }

        public static byte[] MouseFrame(int buttons, int dx, int dy, int wheel, int pan)
        {
            // buttons, dx (LE16), dy (LE16), wheel, pan
            byte[] body = { unchecked((byte)buttons), 0, 0, 0, 0, unchecked((byte)(sbyte)wheel), unchecked((byte)(sbyte)pan) };
            PutLe16(body, 1, dx);
            PutLe16(body, 3, dy);
            return Build(MsgType.MouseReport, body);
        }

        private static void PutLe16(byte[] target, int at, int value)
        {
            target[at] = unchecked((byte)value);
            target[at + 1] = unchecked((byte)(value >> 8));
        }

        /// <summary>Hex of TYPE..last payload byte, e.g. "13-01-01" (verbose TX line).</summary>
        public static string BodyHex(byte[] frame)
        {
            StringBuilder sb = new StringBuilder();
            for (int i = 1; i < frame.Length - 1; i++)
            {
                if (sb.Length > 0)
                {
                    sb.Append('-');
                }
                sb.Append(frame[i].ToString("X2"));
            }
            return sb.ToString();
        }
    }

    /// <summary>Byte-by-byte receiver state machine (spec 04 section 2).</summary>
    internal sealed class FrameParser
    {
        private enum Phase { Idle, Type, Len, Data, Crc }

        private Phase phase = Phase.Idle;
        private byte type;
        private int length;
        private int filled;
        private byte crc;
        private readonly byte[] data = new byte[FrameWriter.PayloadLimit];

        /// <summary>Called for every frame with a good CRC: (type, payload copy).</summary>
        public delegate void FrameSink(byte type, byte[] payload);

        public void Reset()
        {
            phase = Phase.Idle;
        }

        public void Feed(byte[] buffer, int offset, int count, FrameSink sink)
        {
            for (int i = 0; i < count; i++)
            {
                FeedByte(buffer[offset + i], sink);
            }
        }

        public void FeedByte(byte b, FrameSink sink)
        {
            switch (phase)
            {
                case Phase.Idle:
                    if (b == FrameWriter.Sof)
                    {
                        phase = Phase.Type;
                    }
                    break;
                case Phase.Type:
                    type = b;
                    crc = FrameCrc.Step(0, b);
                    phase = Phase.Len;
                    break;
                case Phase.Len:
                    if (b > FrameWriter.PayloadLimit)
                    {
                        phase = (b == FrameWriter.Sof) ? Phase.Type : Phase.Idle;
                    }
                    else
                    {
                        length = b;
                        filled = 0;
                        crc = FrameCrc.Step(crc, b);
                        phase = b > 0 ? Phase.Data : Phase.Crc;
                    }
                    break;
                case Phase.Data:
                    data[filled++] = b;
                    crc = FrameCrc.Step(crc, b);
                    if (filled >= length)
                    {
                        phase = Phase.Crc;
                    }
                    break;
                default: // Phase.Crc
                    phase = Phase.Idle;
                    if (b == crc && sink != null)
                    {
                        byte[] copy = new byte[length];
                        Buffer.BlockCopy(data, 0, copy, 0, length);
                        sink(type, copy);
                    }
                    break;
            }
        }
    }

    /// <summary>Decoded MASTER_REPORT payload plus the host's "connected" flag (spec 04 section 6).</summary>
    internal sealed class StatusRecord
    {
        public const byte FlagByButton = 0x01;
        public const byte FlagHostAlive = 0x04;
        public const byte FlagRejected = 0x08;
        public const byte FlagBySlavePc = 0x10;

        public const byte SlaveEnumerated = 0x01;
        public const byte SlaveSuspended = 0x02;
        public const byte SlaveMasterSeen = 0x04;
        public const byte SlaveHeard = 0x80;

        public const int SlaveCount = 3;

        public bool Online;
        public byte MasterFlagBits;
        public byte ActiveTarget;
        public ushort MasterVersion;
        public readonly byte[] SlaveState = new byte[SlaveCount];
        public readonly byte[] SlaveLeds = new byte[SlaveCount];
        public readonly ushort[] SlaveVersion = new ushort[SlaveCount];

        /// <summary>Decodes a payload of at least 16 bytes. Returns null when it is shorter.</summary>
        public static StatusRecord Decode(byte[] payload)
        {
            if (payload == null || payload.Length < 16)
            {
                return null;
            }
            StatusRecord r = new StatusRecord();
            r.Online = true;
            r.MasterFlagBits = payload[0];
            r.ActiveTarget = payload[1];
            r.MasterVersion = (ushort)(payload[2] | (payload[3] << 8));
            for (int n = 0; n < SlaveCount; n++)
            {
                int o = 4 + n * 4;
                r.SlaveState[n] = payload[o];
                r.SlaveLeds[n] = payload[o + 1];
                r.SlaveVersion[n] = (ushort)(payload[o + 2] | (payload[o + 3] << 8));
            }
            return r;
        }

        public StatusRecord Snapshot()
        {
            StatusRecord c = new StatusRecord();
            c.CopyFrom(this);
            return c;
        }

        public void CopyFrom(StatusRecord o)
        {
            Online = o.Online;
            MasterFlagBits = o.MasterFlagBits;
            ActiveTarget = o.ActiveTarget;
            MasterVersion = o.MasterVersion;
            Array.Copy(o.SlaveState, SlaveState, SlaveCount);
            Array.Copy(o.SlaveLeds, SlaveLeds, SlaveCount);
            Array.Copy(o.SlaveVersion, SlaveVersion, SlaveCount);
        }

        /// <summary>Back to "not connected, everything zero" (spec 08 section 5.3 step 4).</summary>
        public void Clear()
        {
            Online = false;
            MasterFlagBits = 0;
            ActiveTarget = 0;
            for (int n = 0; n < SlaveCount; n++)
            {
                SlaveState[n] = 0;
            }
        }

        /// <summary>True when flags, target, a SLAVE state or a LED byte differ. Versions are ignored.</summary>
        public bool DiffersIgnoringVersions(StatusRecord o)
        {
            if (Online != o.Online || MasterFlagBits != o.MasterFlagBits || ActiveTarget != o.ActiveTarget)
            {
                return true;
            }
            for (int n = 0; n < SlaveCount; n++)
            {
                if (SlaveState[n] != o.SlaveState[n] || SlaveLeds[n] != o.SlaveLeds[n])
                {
                    return true;
                }
            }
            return false;
        }

        /// <summary>slave is 1..3.</summary>
        public bool Heard(int slave)
        {
            return (SlaveState[slave - 1] & SlaveHeard) != 0;
        }

        public bool Enumerated(int slave)
        {
            return (SlaveState[slave - 1] & SlaveEnumerated) != 0;
        }

        public bool IsReady(int slave)
        {
            return (SlaveState[slave - 1] & (SlaveHeard | SlaveEnumerated)) == (SlaveHeard | SlaveEnumerated);
        }

        public bool Has(byte flag)
        {
            return (MasterFlagBits & flag) != 0;
        }

        /// <summary>The verbose "status:" line (spec 08 section 4.5 step 2).</summary>
        public string ToVerboseLine()
        {
            StringBuilder sb = new StringBuilder();
            sb.AppendFormat(CultureInfo.InvariantCulture, "status: conn={0} target={1} button={2} refused={3}",
                Online, ActiveTarget, Has(FlagByButton), Has(FlagRejected));
            for (int n = 1; n <= SlaveCount; n++)
            {
                sb.AppendFormat(CultureInfo.InvariantCulture, " | slave{0} link={1} usb={2} leds=0x{3}",
                    n, Heard(n), Enumerated(n), SlaveLeds[n - 1].ToString("X2"));
            }
            return sb.ToString();
        }

        /// <summary>Version word as "major.minor" with a two-digit decimal minor.</summary>
        public static string VersionText(int version)
        {
            return string.Format(CultureInfo.InvariantCulture, "{0}.{1}",
                (version >> 8) & 0xFF, (version & 0xFF).ToString("00", CultureInfo.InvariantCulture));
        }
    }
}
