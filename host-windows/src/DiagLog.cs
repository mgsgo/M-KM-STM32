// SPDX-License-Identifier: MIT
// Copyright (c) 2026 mgsgo
//
// Asynchronous log writer (spec 08 section 11). Callers only enqueue; one
// background thread does the disk I/O, so hook callbacks never block on it.
//   UsbKmHost-diag.log  written on every run: lifecycle events, never key or mouse data
//   UsbKmHost.log       created only when the program is started with /log; it gets all
//                       lines, including the key and mouse traces

using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Text;
using System.Threading;

namespace UsbKm.WinHost
{
    internal static class DiagLog
    {
        public const string DiagFileName = "UsbKmHost-diag.log";
        public const string DiagOldFileName = "UsbKmHost-diag.log.old";
        public const string VerboseFileName = "UsbKmHost.log";
        private const long RotateBytes = 524288;

        private struct Entry
        {
            public string Text;
            public bool ToDiag;
        }

        private static readonly object gate = new object();
        private static readonly Queue<Entry> pending = new Queue<Entry>();
        private static readonly AutoResetEvent wake = new AutoResetEvent(false);
        private static StreamWriter diagWriter;
        private static StreamWriter verboseWriter;
        private static Thread worker;
        private static volatile bool verboseOn;
        private static int inFlight;

        /// <summary>True when /log was given; check before building an expensive verbose line.</summary>
        public static bool VerboseEnabled { get { return verboseOn; } }

        public static void Begin(string directory, bool withVerbose)
        {
            string diagFile = Path.Combine(directory, DiagFileName);
            try
            {
                FileInfo fi = new FileInfo(diagFile);
                if (fi.Exists && fi.Length > RotateBytes)
                {
                    string old = Path.Combine(directory, DiagOldFileName);
                    if (File.Exists(old))
                    {
                        File.Delete(old);
                    }
                    File.Move(diagFile, old);
                }
            }
            catch (Exception)
            {
                // Rotation is best effort; keep appending to the current file.
            }

            Encoding utf8 = new UTF8Encoding(false);
            try
            {
                FileStream fs = new FileStream(diagFile, FileMode.Append, FileAccess.Write,
                    FileShare.ReadWrite | FileShare.Delete);
                diagWriter = new StreamWriter(fs, utf8);
            }
            catch (Exception)
            {
                diagWriter = null;
            }

            if (withVerbose)
            {
                try
                {
                    FileStream fs = new FileStream(Path.Combine(directory, VerboseFileName), FileMode.Create,
                        FileAccess.Write, FileShare.ReadWrite | FileShare.Delete);
                    verboseWriter = new StreamWriter(fs, utf8);
                    verboseOn = true;
                }
                catch (Exception)
                {
                    verboseWriter = null;
                }
            }

            worker = new Thread(WriterLoop);
            worker.IsBackground = true;
            worker.Name = "log writer";
            worker.Start();
        }

        /// <summary>Lifecycle line: goes to the diag log and, with /log, to the verbose log.</summary>
        public static void Event(string message)
        {
            Enqueue(message, true);
        }

        public static void Event(string format, params object[] args)
        {
            Enqueue(string.Format(CultureInfo.InvariantCulture, format, args), true);
        }

        /// <summary>Verbose-only line (may contain key/mouse content). Dropped without /log.</summary>
        public static void Verbose(string message)
        {
            if (verboseOn)
            {
                Enqueue(message, false);
            }
        }

        /// <summary>Wait up to 500 ms (50 x 10 ms) for the queue to drain.</summary>
        public static void Drain()
        {
            wake.Set();
            for (int i = 0; i < 50; i++)
            {
                lock (gate)
                {
                    if (pending.Count == 0 && inFlight == 0)
                    {
                        return;
                    }
                }
                Thread.Sleep(10);
            }
        }

        private static void Enqueue(string message, bool toDiag)
        {
            Entry e;
            e.Text = DateTime.Now.ToString("yyyy-MM-dd HH:mm:ss.fff", CultureInfo.InvariantCulture) + " " + message;
            e.ToDiag = toDiag;
            lock (gate)
            {
                pending.Enqueue(e);
            }
            wake.Set();
        }

        private static void WriterLoop()
        {
            List<Entry> batch = new List<Entry>();
            while (true)
            {
                wake.WaitOne(200);
                lock (gate)
                {
                    while (pending.Count > 0)
                    {
                        batch.Add(pending.Dequeue());
                    }
                    inFlight = batch.Count;
                }
                if (batch.Count == 0)
                {
                    continue;
                }
                try
                {
                    foreach (Entry e in batch)
                    {
                        if (e.ToDiag && diagWriter != null)
                        {
                            diagWriter.WriteLine(e.Text);
                        }
                        if (verboseWriter != null)
                        {
                            verboseWriter.WriteLine(e.Text);
                        }
                    }
                    if (diagWriter != null)
                    {
                        diagWriter.Flush();
                    }
                    if (verboseWriter != null)
                    {
                        verboseWriter.Flush();
                    }
                }
                catch (Exception)
                {
                    // A full disk or a locked file must never take the program down.
                }
                batch.Clear();
                lock (gate)
                {
                    inFlight = 0;
                }
            }
        }
    }
}
