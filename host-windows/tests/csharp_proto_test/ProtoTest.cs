// SPDX-License-Identifier: MIT
// Copyright (c) 2026 mgsgo
//
// Checks the UsbKmHost wire-protocol code against docs/spec/11-test-vectors.md.
// Built together with the WinForms-free files from ..\..\src by build_and_run.cmd.

using System;
using System.Collections.Generic;
using System.Globalization;
using System.Text;

namespace UsbKm.WinHost.Tests
{
    internal static class ProtoTest
    {
        private static int failures;
        private static int checks;

        private static int Main()
        {
            CheckCrc();
            CheckFrames();
            CheckStatusRecords();
            CheckParser();
            CheckKeyMap();
            CheckKeyboardSequence();
            CheckMouse();
            CheckHotkey();
            CheckMisc();

            Console.WriteLine("{0} checks, {1} failures", checks, failures);
            Console.WriteLine(failures == 0 ? "PASS" : "FAIL");
            return failures == 0 ? 0 : 1;
        }

        // ---- helpers ---------------------------------------------------------

        private static byte[] Hex(string s)
        {
            string[] parts = s.Split(new[] { ' ' }, StringSplitOptions.RemoveEmptyEntries);
            byte[] b = new byte[parts.Length];
            for (int i = 0; i < parts.Length; i++)
            {
                b[i] = byte.Parse(parts[i], NumberStyles.HexNumber, CultureInfo.InvariantCulture);
            }
            return b;
        }

        private static string ToHex(byte[] b)
        {
            StringBuilder sb = new StringBuilder();
            foreach (byte x in b)
            {
                if (sb.Length > 0) sb.Append(' ');
                sb.Append(x.ToString("X2"));
            }
            return sb.ToString();
        }

        private static void Expect(bool ok, string what)
        {
            checks++;
            if (!ok)
            {
                failures++;
                Console.WriteLine("FAIL: " + what);
            }
        }

        private static void ExpectEqual(string expected, string actual, string what)
        {
            Expect(expected == actual, string.Format("{0}: expected [{1}] got [{2}]", what, expected, actual));
        }

        // ---- section 1: CRC --------------------------------------------------

        private static void CheckCrc()
        {
            byte[] ascii = Encoding.ASCII.GetBytes("123456789");
            Expect(FrameCrc.Compute(ascii, 0, ascii.Length) == 0xF4, "CRC check value 0xF4");
            string[][] cases =
            {
                new[] { "10 00", "57" }, new[] { "03 00", "3F" }, new[] { "00", "00" },
                new[] { "FF", "F3" }, new[] { "A5", "72" },
            };
            foreach (string[] c in cases)
            {
                byte[] d = Hex(c[0]);
                ExpectEqual(c[1], FrameCrc.Compute(d, 0, d.Length).ToString("X2"), "CRC of " + c[0]);
            }

            string table =
                "00 07 0E 09 1C 1B 12 15 38 3F 36 31 24 23 2A 2D " +
                "70 77 7E 79 6C 6B 62 65 48 4F 46 41 54 53 5A 5D " +
                "E0 E7 EE E9 FC FB F2 F5 D8 DF D6 D1 C4 C3 CA CD " +
                "90 97 9E 99 8C 8B 82 85 A8 AF A6 A1 B4 B3 BA BD " +
                "C7 C0 C9 CE DB DC D5 D2 FF F8 F1 F6 E3 E4 ED EA " +
                "B7 B0 B9 BE AB AC A5 A2 8F 88 81 86 93 94 9D 9A " +
                "27 20 29 2E 3B 3C 35 32 1F 18 11 16 03 04 0D 0A " +
                "57 50 59 5E 4B 4C 45 42 6F 68 61 66 73 74 7D 7A " +
                "89 8E 87 80 95 92 9B 9C B1 B6 BF B8 AD AA A3 A4 " +
                "F9 FE F7 F0 E5 E2 EB EC C1 C6 CF C8 DD DA D3 D4 " +
                "69 6E 67 60 75 72 7B 7C 51 56 5F 58 4D 4A 43 44 " +
                "19 1E 17 10 05 02 0B 0C 21 26 2F 28 3D 3A 33 34 " +
                "4E 49 40 47 52 55 5C 5B 76 71 78 7F 6A 6D 64 63 " +
                "3E 39 30 37 22 25 2C 2B 06 01 08 0F 1A 1D 14 13 " +
                "AE A9 A0 A7 B2 B5 BC BB 96 91 98 9F 8A 8D 84 83 " +
                "DE D9 D0 D7 C2 C5 CC CB E6 E1 E8 EF FA FD F4 F3";
            byte[] t = Hex(table);
            Expect(t.Length == 256, "table text has 256 entries");
            int bad = 0;
            for (int i = 0; i < 256; i++)
            {
                if (FrameCrc.TableEntry(i) != t[i]) bad++;
            }
            Expect(bad == 0, string.Format("CRC table matches spec 11 ({0} mismatches)", bad));
        }

        // ---- section 2: frames -----------------------------------------------

        private static void CheckFrames()
        {
            ExpectFrame("STATUS_POLL", FrameWriter.Empty(MsgType.StatusPoll), "A5 10 00 57");
            ExpectFrame("TARGET_SET 0", FrameWriter.TargetSet(0), "A5 13 01 00 0A");
            ExpectFrame("TARGET_SET 1", FrameWriter.TargetSet(1), "A5 13 01 01 0D");
            ExpectFrame("ALL_UP", FrameWriter.Empty(MsgType.AllUp), "A5 03 00 3F");
            ExpectFrame("MASTER_TO_BOOT", FrameWriter.Empty(MsgType.MasterToBoot), "A5 11 00 42");
            ExpectFrame("SLAVE_TO_BOOT_FWD 2", FrameWriter.SlaveToBootFwd(2), "A5 12 01 02 6F");
            ExpectFrame("SLAVE_TO_BOOT_FWD empty", FrameWriter.Empty(MsgType.SlaveToBootFwd), "A5 12 00 7D");
            ExpectFrame("SLAVE_TO_BOOT", FrameWriter.Empty(MsgType.SlaveToBoot), "A5 20 00 AE");
            ExpectFrame("KBD a", FrameWriter.Keyboard(Hex("00 00 04 00 00 00 00 00")), "A5 01 08 00 00 04 00 00 00 00 00 0D");
            ExpectFrame("KBD shift+a", FrameWriter.Keyboard(Hex("02 00 04 00 00 00 00 00")), "A5 01 08 02 00 04 00 00 00 00 00 2B");
            ExpectFrame("KBD all up", FrameWriter.Keyboard(new byte[8]), "A5 01 08 00 00 00 00 00 00 00 00 A9");
            ExpectFrame("MOUSE +20 +10", FrameWriter.MouseFrame(0, 20, 10, 0, 0), "A5 02 07 00 14 00 0A 00 00 00 2D");
            ExpectFrame("MOUSE b1 -300 +1 w-1", FrameWriter.MouseFrame(1, -300, 1, -1, 0), "A5 02 07 01 D4 FE 01 00 FF 00 6E");
            ExpectFrame("MOUSE 32767 -32767 pan127", FrameWriter.MouseFrame(0, 32767, -32767, 0, 127), "A5 02 07 00 FF 7F 01 80 00 7F ED");
            ExpectFrame("CONSUMER VolUp", FrameWriter.ConsumerFrame(0x00E9), "A5 05 02 E9 00 66");
            ExpectFrame("CONSUMER 0", FrameWriter.ConsumerFrame(0), "A5 05 02 00 00 98");
            ExpectFrame("LINK_BEAT 0", FrameWriter.Build(MsgType.LinkBeat, new byte[] { 0 }), "A5 04 01 00 BE");
            ExpectFrame("LINK_BEAT 1", FrameWriter.Build(MsgType.LinkBeat, new byte[] { 1 }), "A5 04 01 01 B9");
            ExpectFrame("SLAVE_REPORT 05", FrameWriter.Build(MsgType.SlaveReport, Hex("05 01 01 03")), "A5 81 04 05 01 01 03 73");
            ExpectFrame("SLAVE_REPORT probe", FrameWriter.Build(MsgType.SlaveReport, Hex("00 00 01 03")), "A5 81 04 00 00 01 03 56");
            ExpectFrame("BACK_TO_PC_A", FrameWriter.Empty(MsgType.BackToPcA), "A5 83 00 89");

            // A sender truncates to 16 payload bytes.
            byte[] big = FrameWriter.Build(0x7F, new byte[20]);
            Expect(big.Length == 20 && big[2] == 16, "payload truncated to 16");

            ExpectEqual("13-01-01", FrameWriter.BodyHex(FrameWriter.TargetSet(1)), "verbose TX body hex");
        }

        private static void ExpectFrame(string name, byte[] actual, string expected)
        {
            ExpectEqual(expected, ToHex(actual), "frame " + name);
        }

        // ---- section 3: status records ---------------------------------------

        private static void CheckStatusRecords()
        {
            string[][] samples =
            {
                new[] { "04 00 01 03 00 00 00 00 00 00 00 00 00 00 00 00", "A5 82 10 04 00 01 03 00 00 00 00 00 00 00 00 00 00 00 00 89" },
                new[] { "05 01 01 03 85 03 01 03 00 00 00 00 84 00 01 03", "A5 82 10 05 01 01 03 85 03 01 03 00 00 00 00 84 00 01 03 ED" },
                new[] { "0C 00 01 03 85 00 01 03 00 00 00 00 00 00 00 00", "A5 82 10 0C 00 01 03 85 00 01 03 00 00 00 00 00 00 00 00 1E" },
                new[] { "14 00 01 03 85 00 01 03 00 00 00 00 00 00 00 00", "A5 82 10 14 00 01 03 85 00 01 03 00 00 00 00 00 00 00 00 2E" },
                new[] { "04 00 01 03 87 00 01 03 00 00 00 00 00 00 00 00", "A5 82 10 04 00 01 03 87 00 01 03 00 00 00 00 00 00 00 00 B4" },
            };
            List<StatusRecord> decoded = new List<StatusRecord>();
            foreach (string[] s in samples)
            {
                ExpectFrame("MASTER_REPORT " + s[0], FrameWriter.Build(MsgType.MasterReport, Hex(s[0])), s[1]);
                List<KeyValuePair<byte, byte[]>> got = ParseAll(Hex(s[1]));
                Expect(got.Count == 1 && got[0].Key == MsgType.MasterReport && ToHex(got[0].Value) == s[0],
                    "parse MASTER_REPORT " + s[0]);
                decoded.Add(got.Count == 1 ? StatusRecord.Decode(got[0].Value) : null);
            }

            StatusRecord r0 = decoded[0];
            Expect(r0 != null && r0.Has(StatusRecord.FlagHostAlive) && r0.ActiveTarget == 0 && r0.MasterVersion == 0x0301
                && !r0.Heard(1) && !r0.Heard(2) && !r0.Heard(3), "sample 1 decode");

            StatusRecord r1 = decoded[1];
            Expect(r1 != null && r1.Has(StatusRecord.FlagByButton) && r1.Has(StatusRecord.FlagHostAlive)
                && r1.ActiveTarget == 1 && r1.IsReady(1) && r1.SlaveLeds[0] == 0x03 && r1.SlaveVersion[0] == 0x0301
                && !r1.Heard(2) && r1.Heard(3) && !r1.IsReady(3) && r1.SlaveVersion[2] == 0x0301, "sample 2 decode");
            if (r1 != null)
            {
                ExpectEqual("status: conn=True target=1 button=True refused=False | slave1 link=True usb=True leds=0x03 | slave2 link=False usb=False leds=0x00 | slave3 link=True usb=False leds=0x00",
                    r1.ToVerboseLine(), "verbose status line of sample 2");
            }

            StatusRecord r2 = decoded[2];
            Expect(r2 != null && r2.Has(StatusRecord.FlagRejected) && r2.ActiveTarget == 0 && r2.IsReady(1), "sample 3 decode");
            StatusRecord r3 = decoded[3];
            Expect(r3 != null && r3.Has(StatusRecord.FlagBySlavePc) && !r3.Has(StatusRecord.FlagByButton), "sample 4 decode");
            StatusRecord r4 = decoded[4];
            Expect(r4 != null && r4.IsReady(1) && (r4.SlaveState[0] & StatusRecord.SlaveSuspended) != 0, "sample 5 decode");

            // Change detection ignores versions only.
            if (r0 != null)
            {
                StatusRecord v = r0.Snapshot();
                v.MasterVersion = 0x0400;
                v.SlaveVersion[1] = 0x0102;
                Expect(!v.DiffersIgnoringVersions(r0), "version-only change is not a change");
                v.SlaveLeds[0] ^= 0x04;
                Expect(v.DiffersIgnoringVersions(r0), "LED change is a change");
            }

            Expect(StatusRecord.Decode(new byte[15]) == null, "short MASTER_REPORT ignored");
            ExpectEqual("3.01", StatusRecord.VersionText(0x0301), "version text 0x0301");
            ExpectEqual("1.01", StatusRecord.VersionText(0x0101), "version text 0x0101");
        }

        // ---- section 4: parser resync ----------------------------------------

        private static List<KeyValuePair<byte, byte[]>> ParseAll(byte[] stream)
        {
            List<KeyValuePair<byte, byte[]>> list = new List<KeyValuePair<byte, byte[]>>();
            FrameParser p = new FrameParser();
            p.Feed(stream, 0, stream.Length, delegate(byte t, byte[] payload)
            {
                list.Add(new KeyValuePair<byte, byte[]>(t, payload));
            });
            return list;
        }

        private static string Describe(List<KeyValuePair<byte, byte[]>> frames)
        {
            StringBuilder sb = new StringBuilder();
            foreach (KeyValuePair<byte, byte[]> f in frames)
            {
                sb.AppendFormat("({0}:{1})", f.Key.ToString("X2"), ToHex(f.Value));
            }
            return sb.ToString();
        }

        private static void CheckParser()
        {
            Resync("00 13 FF A5 13 01 01 0D", "(13:01)");
            Resync("A5 13 01 02 FB A5 13 01 01 0D", "(13:01)");
            Resync("A5 13 11 A5 13 01 01 0D", "(13:01)");
            Resync("A5 13 A5 13 01 01 0D", "(13:01)");
            Resync("A5 A5 13 01 01 0D", "");
            Resync("A5 13 01 01 0D A5 10 00 57", "(13:01)(10:)");

            // A frame split across packets is reassembled.
            FrameParser p = new FrameParser();
            byte[] full = FrameWriter.Build(MsgType.MasterReport, Hex("05 01 01 03 85 03 01 03 00 00 00 00 84 00 01 03"));
            int count = 0;
            FrameParser.FrameSink sink = delegate(byte t, byte[] payload) { count++; };
            p.Feed(full, 0, 7, sink);
            p.Feed(full, 7, full.Length - 7, sink);
            Expect(count == 1, "split frame delivered once");

            // Host packet holding two frames (spec 11 section 2).
            Resync("A5 01 08 00 00 04 00 00 00 00 00 0D A5 10 00 57", "(01:00 00 04 00 00 00 00 00)(10:)");
        }

        private static void Resync(string input, string expected)
        {
            ExpectEqual(expected, Describe(ParseAll(Hex(input))), "parser " + input);
        }

        // ---- section 9: key mapping ------------------------------------------

        private static void CheckKeyMap()
        {
            Expect(ScanTable.PlainEntryCount == 108, "plain table has 108 entries");
            Expect(ScanTable.ExtendedKeyEntryCount == 24, "extended keyboard table has 24 entries");
            Expect(ScanTable.ExtendedConsumerEntryCount == 18, "extended consumer table has 18 entries");

            ExpectMap("'A'", 0x41, 0x1E, false, 0x04);
            ExpectMap("Enter", 0x0D, 0x1C, false, 0x28);
            ExpectMap("keypad Enter", 0x0D, 0x1C, true, 0x58);
            ExpectMap("Right Alt", 0xA5, 0x38, true, 0xE6);
            ExpectMap("Hangul", 0x15, 0xF2, false, 0x90);
            ExpectMap("Hanja", 0x19, 0xF1, false, 0x91);
            ExpectMap("Pause", 0x13, 0x45, false, 0x48);
            ExpectMap("NumLock", 0x90, 0x45, true, 0x53);
            ExpectMap("PrintScreen", 0x2C, 0x37, true, 0x46);
            ExpectMap("Volume Up", 0xAF, 0x30, true, -0x00E9);
            ExpectMap("fake shift", 0xA0, 0x2A, true, 0);
            ExpectMap("F13", 0x7C, 0x64, false, 0x68);
            ExpectMap("Scroll Lock", 0x91, 0x46, false, 0x47);
            ExpectMap("Ctrl+Break", 0x03, 0x46, true, 0x48);
            ExpectMap("scan 0x55 unmapped", 0x00, 0x55, false, 0);
        }

        private static void ExpectMap(string name, int vk, int scan, bool e0, int expected)
        {
            int got = ScanTable.Translate(vk, scan, e0);
            Expect(got == expected, string.Format("keymap {0}: expected {1} got {2}", name, expected, got));
        }

        private static void CheckKeyboardSequence()
        {
            List<string> payloads = new List<string>();
            KeyboardReportState.FrameSink sink = delegate(byte[] frame)
            {
                byte[] p = new byte[frame[2]];
                Array.Copy(frame, 3, p, 0, p.Length);
                payloads.Add(frame[1].ToString("X2") + ":" + ToHex(p));
            };

            KeyboardReportState k = new KeyboardReportState();
            k.OnKey(0xE1, true, sink);   // Shift down
            k.OnKey(0x04, true, sink);   // 'a' down
            k.OnKey(0x04, false, sink);  // 'a' up
            k.OnKey(0xE1, false, sink);  // Shift up
            ExpectEqual("01:02 00 00 00 00 00 00 00|01:02 00 04 00 00 00 00 00|01:02 00 00 00 00 00 00 00|01:00 00 00 00 00 00 00 00",
                string.Join("|", payloads.ToArray()), "Shift+a report sequence");

            // LANG1 pulse on key-down only.
            payloads.Clear();
            k.OnKey(0x04, true, sink);
            payloads.Clear();
            k.OnKey(0x90, true, sink);
            k.OnKey(0x90, false, sink);
            ExpectEqual("01:00 00 04 90 00 00 00 00|01:00 00 04 00 00 00 00 00",
                string.Join("|", payloads.ToArray()), "LANG1 pulse");
            k.OnKey(0x04, false, sink);

            // Repeated key-down and a 7th key produce no report.
            payloads.Clear();
            k.Reset();
            for (int u = 0x04; u <= 0x0A; u++) k.OnKey(u, true, sink);
            k.OnKey(0x04, true, sink);
            Expect(payloads.Count == 6, "only 6 keys reported, repeats ignored");

            // Consumer: report on change only.
            payloads.Clear();
            k.OnConsumer(0xE9, true, sink);
            k.OnConsumer(0xE9, true, sink);
            k.OnConsumer(0xE9, false, sink);
            ExpectEqual("05:E9 00|05:00 00", string.Join("|", payloads.ToArray()), "consumer reports");
        }

        // ---- mouse accumulator ----------------------------------------------

        private static void CheckMouse()
        {
            List<string> frames = new List<string>();
            MouseAccumulator.MouseSink sink = delegate(byte[] f, int b, int dx, int dy, int w, int p)
            {
                frames.Add(string.Format("b={0} dx={1} dy={2} w={3} p={4}", b, dx, dy, w, p));
            };
            MouseAccumulator m = new MouseAccumulator();
            m.AddMotion(40000, -40000);
            m.AddScroll(-130, 0);
            m.PushPending(sink);
            ExpectEqual("b=0 dx=32767 dy=-32767 w=-127 p=0|b=0 dx=7233 dy=-7233 w=-3 p=0",
                string.Join("|", frames.ToArray()), "mouse clamp and carry");

            frames.Clear();
            m.AddMotion(5, 0);
            m.SetButtons(1, sink);
            ExpectEqual("b=0 dx=5 dy=0 w=0 p=0|b=1 dx=0 dy=0 w=0 p=0",
                string.Join("|", frames.ToArray()), "buttons: motion flushed with old buttons first");

            frames.Clear();
            m.AddMotion(3, 3);
            m.ClearPendingFlag();
            m.PushPending(sink);
            Expect(frames.Count == 0, "cleared pending flag sends nothing");
            m.AddMotion(1, 0);
            m.PushPending(sink);
            ExpectEqual("b=1 dx=4 dy=3 w=0 p=0", string.Join("|", frames.ToArray()),
                "accumulators survive a cleared pending flag (open point 4)");
        }

        // ---- hotkey parsing ---------------------------------------------------

        private static void CheckHotkey()
        {
            HotkeySpec h = HotkeySpec.Parse("Ctrl+Alt+F12");
            Expect(h != null && h.Ctrl && h.Alt && !h.Shift && !h.Win && h.VirtualKey == 0x7B, "Ctrl+Alt+F12");
            h = HotkeySpec.Parse(" control + shift + pause ");
            Expect(h != null && h.Ctrl && h.Shift && h.VirtualKey == 0x13, "control+shift+pause");
            h = HotkeySpec.Parse("Win+Oem3");
            Expect(h != null && h.Win && h.VirtualKey == 0xC0, "Win+Oem3");
            h = HotkeySpec.Parse("Alt+D1");
            Expect(h != null && h.VirtualKey == 0x31, "Alt+D1");
            Expect(HotkeySpec.Parse("Ctrl+Alt") == null, "no key part -> null");
            Expect(Throws("Ctrl+Bogus"), "invalid name throws");
            Expect(Throws(""), "empty text throws (PC A role open point 3)");
            Expect(Throws("Ctrl+123"), "numeric text throws");
            Expect(Throws("Ctrl+None"), "None is not a key");
            HotkeySpec d = HotkeySpec.CreateDefault();
            Expect(d.VirtualKey == 0x7B && d.Ctrl && d.Alt && !d.Shift && !d.Win && d.RegisterModifiers() == 0x4003, "default hotkey");
        }

        private static bool Throws(string text)
        {
            try
            {
                HotkeySpec.Parse(text);
                return false;
            }
            catch (FormatException)
            {
                return true;
            }
        }

        // ---- misc --------------------------------------------------------------

        private static void CheckMisc()
        {
            // The sources are compiled with /codepage:65001; a Korean literal must survive.
            string s = "종료";
            Expect(s.Length == 2 && s[0] == '\uC885' && s[1] == '\uB8CC', "UTF-8 Korean literal compiled correctly");

            // MASTER serial = text between the 2nd and 3rd '#' of the WinUSB path (spec 10 section 1).
            ExpectEqual("0123456789ABCDEF01234567",
                MasterChannel.SerialFromPath(@"\\?\usb#vid_1209&pid_0002#0123456789abcdef01234567#{8a3f2c61-5b7e-4d19-a2c4-6e0f9b13d7a5}"),
                "serial from device path");
            ExpectEqual("", MasterChannel.SerialFromPath(@"\\?\usb#vid_1209&pid_0002"), "serial from short path");
        }
    }
}
