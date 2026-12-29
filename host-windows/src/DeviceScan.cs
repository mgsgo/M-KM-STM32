// SPDX-License-Identifier: MIT
// Copyright (c) 2026 mgsgo
//
// Device presence helpers (spec 08 sections 1.8 and 10).

using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;

namespace UsbKm.WinHost
{
    /// <summary>
    /// USB identity of the boards (include/usb_ids.h, spec 01). This is the only place where the
    /// Windows program spells the VID and PIDs; change them here together with usb_ids.h.
    /// </summary>
    internal static class UsbIds
    {
        public const string VidHex = "1209";
        public const string PidMasterHex = "0002";
        public const string PidSlaveHex = "0003";
    }

    internal static class DeviceScan
    {
        /// <summary>MASTER WinUSB DeviceInterfaceGUID (spec 01 section 4).</summary>
        public static readonly Guid MasterInterfaceGuid = new Guid("8A3F2C61-5B7E-4D19-A2C4-6E0F9B13D7A5");

        /// <summary>Lower-case device-path fragment of the SLAVE board (VID/PID from UsbIds).</summary>
        public const string SlaveHidMatch = "vid_" + UsbIds.VidHex + "&pid_" + UsbIds.PidSlaveHex;
        public const string SlaveVendorInterfaceMatch = "mi_02";

        /// <summary>Paths of the present device interfaces of a class GUID.</summary>
        public static List<string> PresentInterfaces(Guid interfaceClass)
        {
            List<string> paths = new List<string>();
            IntPtr set = WinApi.SetupDiGetClassDevs(ref interfaceClass, IntPtr.Zero, IntPtr.Zero,
                WinApi.DIGCF_PRESENT | WinApi.DIGCF_DEVICEINTERFACE);
            if (set == IntPtr.Zero || set == new IntPtr(-1))
            {
                return paths;
            }
            try
            {
                for (uint index = 0; ; index++)
                {
                    WinApi.SP_DEVICE_INTERFACE_DATA data = new WinApi.SP_DEVICE_INTERFACE_DATA();
                    data.cbSize = (uint)Marshal.SizeOf(typeof(WinApi.SP_DEVICE_INTERFACE_DATA));
                    if (!WinApi.SetupDiEnumDeviceInterfaces(set, IntPtr.Zero, ref interfaceClass, index, ref data))
                    {
                        break;
                    }
                    string path = DetailPath(set, ref data);
                    if (path != null)
                    {
                        paths.Add(path);
                    }
                }
            }
            finally
            {
                WinApi.SetupDiDestroyDeviceInfoList(set);
            }
            return paths;
        }

        private static string DetailPath(IntPtr set, ref WinApi.SP_DEVICE_INTERFACE_DATA data)
        {
            uint required;
            WinApi.SetupDiGetDeviceInterfaceDetail(set, ref data, IntPtr.Zero, 0, out required, IntPtr.Zero);
            if (required < 6)
            {
                return null;
            }
            IntPtr buffer = Marshal.AllocHGlobal((int)required);
            try
            {
                // SP_DEVICE_INTERFACE_DETAIL_DATA_W: cbSize is 8 on x64, the path starts at offset 4.
                Marshal.WriteInt32(buffer, 8);
                uint unused;
                if (!WinApi.SetupDiGetDeviceInterfaceDetail(set, ref data, buffer, required, out unused, IntPtr.Zero))
                {
                    return null;
                }
                return Marshal.PtrToStringUni(new IntPtr(buffer.ToInt64() + 4));
            }
            finally
            {
                Marshal.FreeHGlobal(buffer);
            }
        }

        public static Guid HidGuid()
        {
            Guid g;
            WinApi.HidD_GetHidGuid(out g);
            return g;
        }

        /// <summary>"MASTER present": at least one present interface of the MASTER GUID.</summary>
        public static bool IsMasterAttached()
        {
            try
            {
                return PresentInterfaces(MasterInterfaceGuid).Count > 0;
            }
            catch (Exception)
            {
                return false;
            }
        }

        /// <summary>"SLAVE present": a present HID interface whose path contains vid_1209&amp;pid_0003.</summary>
        public static bool IsSlaveAttached()
        {
            try
            {
                foreach (string p in PresentInterfaces(HidGuid()))
                {
                    if (p.ToLowerInvariant().Contains(SlaveHidMatch))
                    {
                        return true;
                    }
                }
            }
            catch (Exception)
            {
            }
            return false;
        }
    }
}
