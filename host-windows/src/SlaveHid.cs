// SPDX-License-Identifier: MIT
// Copyright (c) 2026 mgsgo
//
// The SLAVE board's vendor HID collection, used by the SLAVE PC role
// (spec 08 section 8.7, feature report contract in spec 10 section 3).

using System;
using Microsoft.Win32.SafeHandles;

namespace UsbKm.WinHost
{
    internal sealed class SlaveHid : IDisposable
    {
        public const byte FeatureReportId = 2;
        public const byte CmdBootloader = 0xB1;
        public const byte CmdBackToPcA = 0xC1;

        private readonly SafeFileHandle handle;
        private readonly int featureLength;

        public ushort Version;
        public byte StateBits;
        public byte LedBits;
        public bool Selected;

        private SlaveHid(SafeFileHandle handle, int featureLength)
        {
            this.handle = handle;
            this.featureLength = featureLength;
        }

        /// <summary>Opens the first matching vendor collection, or returns null.</summary>
        public static SlaveHid TryAttach()
        {
            foreach (string path in DeviceScan.PresentInterfaces(DeviceScan.HidGuid()))
            {
                string lower = path.ToLowerInvariant();
                if (!lower.Contains(DeviceScan.SlaveHidMatch) || !lower.Contains(DeviceScan.SlaveVendorInterfaceMatch))
                {
                    continue;
                }
                SafeFileHandle h = OpenPath(path, WinApi.GENERIC_READ | WinApi.GENERIC_WRITE);
                if (h == null)
                {
                    h = OpenPath(path, 0);
                }
                if (h == null)
                {
                    continue;
                }
                int len = VendorFeatureLength(h);
                if (len >= 6)
                {
                    return new SlaveHid(h, len);
                }
                h.Dispose();
            }
            return null;
        }

        private static SafeFileHandle OpenPath(string path, uint desiredAccess)
        {
            SafeFileHandle h = WinApi.CreateFile(path, desiredAccess, WinApi.FILE_SHARE_READ | WinApi.FILE_SHARE_WRITE,
                IntPtr.Zero, WinApi.OPEN_EXISTING, 0, IntPtr.Zero);
            if (h.IsInvalid)
            {
                h.Dispose();
                return null;
            }
            return h;
        }

        /// <summary>Feature report length of a vendor collection (UsagePage &gt;= 0xFF00), else 0.</summary>
        private static int VendorFeatureLength(SafeFileHandle h)
        {
            IntPtr preparsed;
            if (!WinApi.HidD_GetPreparsedData(h, out preparsed))
            {
                return 0;
            }
            try
            {
                WinApi.HIDP_CAPS hidCaps;
                if (WinApi.HidP_GetCaps(preparsed, out hidCaps) != WinApi.HIDP_STATUS_SUCCESS)
                {
                    return 0;
                }
                if (hidCaps.UsagePage < 0xFF00)
                {
                    return 0;
                }
                return hidCaps.FeatureReportByteLength;
            }
            finally
            {
                WinApi.HidD_FreePreparsedData(preparsed);
            }
        }

        /// <summary>GET_FEATURE report 2: [2, ver lo, ver hi, flags, LEDs, selected, ...].</summary>
        public bool Refresh()
        {
            byte[] b = new byte[featureLength];
            b[0] = FeatureReportId;
            if (!WinApi.HidD_GetFeature(handle, b, (uint)b.Length))
            {
                return false;
            }
            Version = (ushort)(b[1] | (b[2] << 8));
            StateBits = b[3];
            LedBits = b[4];
            Selected = b[5] != 0;
            return true;
        }

        /// <summary>SET_FEATURE report 2: [2, command, letter1, letter2, 0...].</summary>
        public bool SendCommand(byte command, char letter1, char letter2)
        {
            byte[] b = new byte[featureLength];
            b[0] = FeatureReportId;
            b[1] = command;
            b[2] = (byte)letter1;
            b[3] = (byte)letter2;
            return WinApi.HidD_SetFeature(handle, b, (uint)b.Length);
        }

        public void Dispose()
        {
            handle.Dispose();
        }
    }
}
