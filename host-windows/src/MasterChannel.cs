// SPDX-License-Identifier: MIT
// Copyright (c) 2026 mgsgo
//
// Connection to the MASTER board over its WinUSB vendor interface (spec 08 section 5).
//
//   producers (hook thread, UI thread) -> frame queue / mouse accumulator  (short lock)
//   sender thread  : opens the device, packs frames into 64-byte OUT packets, keep-alive,
//                    detects silence and failures, closes
//   reader thread  : one per connection, parses IN packets, keeps the status record

using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.Runtime.InteropServices;
using System.Threading;
using Microsoft.Win32.SafeHandles;

namespace UsbKm.WinHost
{
    internal sealed class MasterChannel
    {
        private const byte PipeOut = 0x01;
        private const byte PipeIn = 0x82;
        private const int PacketSize = 64;
        private const int StatusSilenceMs = 2000;
        private const int RetryMs = 1000;
        private const int KeepAliveMs = 100;

        /// <summary>Raised from a worker thread with a private copy of the status.</summary>
        public event Action<StatusRecord> StatusUpdated;

        private readonly object gate = new object();
        private readonly Queue<byte[]> frames = new Queue<byte[]>();
        private readonly MouseAccumulator mouse = new MouseAccumulator();
        private readonly AutoResetEvent wake = new AutoResetEvent(false);
        private readonly Stopwatch clock = Stopwatch.StartNew();
        private readonly StatusRecord status = new StatusRecord();

        private volatile bool running;
        private volatile bool linkOpen;
        private volatile bool inboundFailed;
        private long lastReceiveMs;
        private string openFailure = string.Empty;
        private string loggedOpenFailure;
        private string serial = string.Empty;

        private Thread outboundThread;
        private Thread inboundThread;
        private SafeFileHandle file;
        private IntPtr usb = IntPtr.Zero;

        private readonly MouseAccumulator.MouseSink enqueueMouse;

        public MasterChannel()
        {
            enqueueMouse = EnqueueMouseFrame;
        }

        // ---- queries --------------------------------------------------------

        public StatusRecord CurrentStatus()
        {
            lock (gate)
            {
                return status.Snapshot();
            }
        }

        /// <summary>"" while the MASTER is simply absent; an error text when opening failed.</summary>
        public string OpenFailureText
        {
            get
            {
                lock (gate)
                {
                    return openFailure;
                }
            }
        }

        public string BoardSerial
        {
            get
            {
                lock (gate)
                {
                    return serial;
                }
            }
        }

        // ---- producer side ----------------------------------------------------

        public void QueueFrame(byte[] frame)
        {
            if (DiagLog.VerboseEnabled)
            {
                DiagLog.Verbose("TX " + FrameWriter.BodyHex(frame));
            }
            Monitor.Enter(gate);
            try
            {
                mouse.PushPending(enqueueMouse); // keep ordering with motion queued earlier
                frames.Enqueue(frame);
            }
            finally
            {
                Monitor.Exit(gate);
            }
            wake.Set();
        }

        public void AddMotion(int dx, int dy)
        {
            Monitor.Enter(gate);
            try
            {
                mouse.AddMotion(dx, dy);
            }
            finally
            {
                Monitor.Exit(gate);
            }
            wake.Set();
        }

        public void AddScroll(int wheel, int pan)
        {
            Monitor.Enter(gate);
            try
            {
                mouse.AddScroll(wheel, pan);
            }
            finally
            {
                Monitor.Exit(gate);
            }
            wake.Set();
        }

        public void SetButtons(int buttons)
        {
            lock (gate)
            {
                mouse.SetButtons(buttons, enqueueMouse);
            }
            wake.Set();
        }

        /// <summary>Drop everything queued, forget mouse state, queue ALL_UP.</summary>
        public void ResetAndRelease()
        {
            byte[] allUp = FrameWriter.Empty(MsgType.AllUp);
            if (DiagLog.VerboseEnabled)
            {
                DiagLog.Verbose("TX " + FrameWriter.BodyHex(allUp));
            }
            lock (gate)
            {
                frames.Clear();
                mouse.Reset();
                frames.Enqueue(allUp);
            }
            wake.Set();
        }

        // Called with the lock held.
        private void EnqueueMouseFrame(byte[] frame, int b, int dx, int dy, int w, int p)
        {
            frames.Enqueue(frame);
            if (DiagLog.VerboseEnabled)
            {
                DiagLog.Verbose(string.Format(CultureInfo.InvariantCulture,
                    "TX MOUSE b={0} dx={1} dy={2} w={3} p={4}", b, dx, dy, w, p));
            }
        }

        // ---- lifecycle ------------------------------------------------------------

        public void Launch()
        {
            running = true;
            outboundThread = new Thread(PumpOutbound);
            outboundThread.IsBackground = true;
            outboundThread.Name = "MASTER sender";
            outboundThread.Start();
        }

        /// <summary>
        /// Stops the worker. While still connected, TARGET_SET [0] (when asked) and ALL_UP are
        /// written synchronously in one packet before the device is closed (spec 08 open point 1).
        /// </summary>
        public void Shutdown(bool sendTargetZero)
        {
            running = false;
            wake.Set();
            if (outboundThread != null && !outboundThread.Join(2000))
            {
                DiagLog.Event("sender thread did not stop");
            }
            if (linkOpen)
            {
                List<byte> packet = new List<byte>();
                if (sendTargetZero)
                {
                    byte[] t = FrameWriter.TargetSet(0);
                    DiagLog.Verbose("TX " + FrameWriter.BodyHex(t));
                    packet.AddRange(t);
                }
                byte[] up = FrameWriter.Empty(MsgType.AllUp);
                DiagLog.Verbose("TX " + FrameWriter.BodyHex(up));
                packet.AddRange(up);
                byte[] buf = packet.ToArray();
                uint written;
                if (!WinApi.WinUsb_WritePipe(usb, PipeOut, buf, (uint)buf.Length, out written, IntPtr.Zero))
                {
                    DiagLog.Event("final release write failed, error {0}", Marshal.GetLastWin32Error());
                }
            }
            Disconnect("exit");
        }

        // ---- sender thread ------------------------------------------------------

        private long Now()
        {
            return clock.ElapsedMilliseconds;
        }

        private void PumpOutbound()
        {
            long retryAtMs = 0;
            long nextKeepAlive = 0;
            byte[] packet = new byte[PacketSize];

            while (running)
            {
                try
                {
                    long now = Now();
                    if (linkOpen && inboundFailed)
                    {
                        Disconnect("read failed");
                    }
                    else if (linkOpen && now - Interlocked.Read(ref lastReceiveMs) > StatusSilenceMs)
                    {
                        Disconnect("no status from MASTER for 2000 ms");
                    }

                    if (!linkOpen)
                    {
                        if (now >= retryAtMs)
                        {
                            if (AttemptConnect())
                            {
                                nextKeepAlive = Now();
                            }
                            else
                            {
                                retryAtMs = Now() + RetryMs;
                            }
                        }
                        if (!linkOpen)
                        {
                            lock (gate)
                            {
                                frames.Clear();
                                mouse.ClearPendingFlag();
                            }
                            wake.WaitOne(200);
                            continue;
                        }
                    }

                    int used = 0;
                    lock (gate)
                    {
                        mouse.PushPending(enqueueMouse);
                        while (frames.Count > 0 && used + frames.Peek().Length <= PacketSize)
                        {
                            byte[] f = frames.Dequeue();
                            Buffer.BlockCopy(f, 0, packet, used, f.Length);
                            used += f.Length;
                        }
                    }
                    now = Now();
                    if (now >= nextKeepAlive && used + 4 <= PacketSize)
                    {
                        byte[] poll = FrameWriter.Empty(MsgType.StatusPoll);
                        Buffer.BlockCopy(poll, 0, packet, used, poll.Length);
                        used += poll.Length;
                        nextKeepAlive = now + KeepAliveMs;
                    }

                    if (used == 0)
                    {
                        long wait = nextKeepAlive - Now();
                        if (wait < 1)
                        {
                            wait = 1;
                        }
                        wake.WaitOne((int)Math.Min(wait, KeepAliveMs));
                        continue;
                    }

                    uint written;
                    if (!WinApi.WinUsb_WritePipe(usb, PipeOut, packet, (uint)used, out written, IntPtr.Zero))
                    {
                        Disconnect(string.Format("write failed, error {0}", Marshal.GetLastWin32Error()));
                    }
                }
                catch (Exception ex)
                {
                    DiagLog.Event("link sender error: " + ex.Message);
                    Thread.Sleep(100);
                }
            }
        }

        private void SetOpenFailure(string text)
        {
            lock (gate)
            {
                openFailure = text;
            }
            if (text != loggedOpenFailure)
            {
                loggedOpenFailure = text;
                DiagLog.Event("MASTER open: " + (text.Length == 0 ? "not present" : text));
            }
        }

        private bool AttemptConnect()
        {
            List<string> paths = DeviceScan.PresentInterfaces(DeviceScan.MasterInterfaceGuid);
            if (paths.Count == 0)
            {
                SetOpenFailure(string.Empty);
                return false;
            }
            string path = paths[0];
            SafeFileHandle h = WinApi.CreateFile(path, WinApi.GENERIC_READ | WinApi.GENERIC_WRITE,
                WinApi.FILE_SHARE_READ | WinApi.FILE_SHARE_WRITE, IntPtr.Zero, WinApi.OPEN_EXISTING,
                WinApi.FILE_ATTRIBUTE_NORMAL | WinApi.FILE_FLAG_OVERLAPPED, IntPtr.Zero);
            if (h.IsInvalid)
            {
                int err = Marshal.GetLastWin32Error();
                h.Dispose();
                SetOpenFailure(err == 5
                    ? "in use by another process/session (error 5)"
                    : string.Format("CreateFile error {0}", err));
                return false;
            }
            IntPtr winusb;
            if (!WinApi.WinUsb_Initialize(h, out winusb))
            {
                int err = Marshal.GetLastWin32Error();
                h.Dispose();
                SetOpenFailure(string.Format("WinUsb_Initialize error {0}", err));
                return false;
            }

            uint inTimeout = 200;
            uint outTimeout = 500;
            WinApi.WinUsb_SetPipePolicy(winusb, PipeIn, WinApi.PIPE_TRANSFER_TIMEOUT, 4, ref inTimeout);
            WinApi.WinUsb_SetPipePolicy(winusb, PipeOut, WinApi.PIPE_TRANSFER_TIMEOUT, 4, ref outTimeout);

            // Bring both data toggles back to DATA0 and drop a stale status packet.
            WinApi.WinUsb_ResetPipe(winusb, PipeOut);
            WinApi.WinUsb_ResetPipe(winusb, PipeIn);
            WinApi.WinUsb_FlushPipe(winusb, PipeIn);

            string sn = SerialFromPath(path);
            file = h;
            usb = winusb;
            lock (gate)
            {
                serial = sn;
                openFailure = string.Empty;
            }
            loggedOpenFailure = null;
            Interlocked.Exchange(ref lastReceiveMs, Now());
            inboundFailed = false;
            linkOpen = true;
            DiagLog.Event("MASTER connected, SN " + sn);

            inboundThread = new Thread(PumpInbound);
            inboundThread.IsBackground = true;
            inboundThread.Name = "MASTER reader";
            inboundThread.Start(winusb);
            return true;
        }

        /// <summary>Text between the 2nd and 3rd '#' of the device path, upper-cased.</summary>
        public static string SerialFromPath(string path)
        {
            int a = path.IndexOf('#');
            int b = a < 0 ? -1 : path.IndexOf('#', a + 1);
            int c = b < 0 ? -1 : path.IndexOf('#', b + 1);
            if (c < 0)
            {
                return string.Empty;
            }
            return path.Substring(b + 1, c - b - 1).ToUpperInvariant();
        }

        private void Disconnect(string reason)
        {
            if (!linkOpen && usb == IntPtr.Zero && file == null)
            {
                return; // never opened or already closed: nothing to log or report
            }
            linkOpen = false;
            if (usb != IntPtr.Zero)
            {
                WinApi.WinUsb_AbortPipe(usb, PipeIn);
                WinApi.WinUsb_AbortPipe(usb, PipeOut);
            }
            if (inboundThread != null && !inboundThread.Join(1000))
            {
                DiagLog.Event("reader thread did not stop");
            }
            inboundThread = null;
            IntPtr session = usb;
            usb = IntPtr.Zero;
            if (session != IntPtr.Zero)
            {
                WinApi.WinUsb_Free(session);
            }
            SafeFileHandle device = file;
            file = null;
            if (device != null)
            {
                device.Dispose();
            }
            StatusRecord copy;
            lock (gate)
            {
                status.Clear();
                copy = status.Snapshot();
            }
            DiagLog.Event("MASTER disconnected: " + reason);
            Raise(copy);
        }

        private void Raise(StatusRecord copy)
        {
            Action<StatusRecord> h = StatusUpdated;
            if (h != null)
            {
                try
                {
                    h(copy);
                }
                catch (Exception ex)
                {
                    DiagLog.Event("status event handler error: " + ex.Message);
                }
            }
        }

        // ---- reader thread ------------------------------------------------------

        private void PumpInbound(object state)
        {
            IntPtr handle = (IntPtr)state;
            byte[] buffer = new byte[PacketSize];
            FrameParser parser = new FrameParser();
            FrameParser.FrameSink sink = OnFrame;

            while (running && linkOpen)
            {
                uint count;
                if (WinApi.WinUsb_ReadPipe(handle, PipeIn, buffer, PacketSize, out count, IntPtr.Zero))
                {
                    parser.Feed(buffer, 0, (int)count, sink);
                    continue;
                }
                int code = Marshal.GetLastWin32Error();
                if (code == 121)
                {
                    continue; // ERROR_SEM_TIMEOUT: the 200 ms pipe policy expired
                }
                // 995 = ERROR_OPERATION_ABORTED: the pipe was aborted on purpose
                if (code != 995 && linkOpen)
                {
                    DiagLog.Event("read failed, error {0}", code);
                    inboundFailed = true;
                    wake.Set();
                }
                return;
            }
        }

        private void OnFrame(byte type, byte[] payload)
        {
            if (type != MsgType.MasterReport)
            {
                return;
            }
            StatusRecord rec = StatusRecord.Decode(payload);
            if (rec == null)
            {
                return;
            }
            Interlocked.Exchange(ref lastReceiveMs, Now());
            StatusRecord copy = null;
            lock (gate)
            {
                bool changed = !status.Online || rec.DiffersIgnoringVersions(status);
                status.CopyFrom(rec);
                status.Online = true;
                if (changed)
                {
                    copy = status.Snapshot();
                }
            }
            if (copy != null)
            {
                Raise(copy);
            }
        }
    }
}
