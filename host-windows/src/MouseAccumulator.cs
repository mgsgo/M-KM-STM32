// SPDX-License-Identifier: MIT
// Copyright (c) 2026 mgsgo
//
// Pending mouse state of the link worker (spec 08 section 5.1). Motion and
// scroll are summed until the sender flushes them; values beyond the
// MOUSE_REPORT ranges are carried over into further frames. Not thread-safe:
// the owner serialises access with its own lock.

namespace UsbKm.WinHost
{
    internal sealed class MouseAccumulator
    {
        /// <summary>Receives each MOUSE_REPORT frame and its clamped values.</summary>
        public delegate void MouseSink(byte[] frame, int buttons, int dx, int dy, int wheel, int pan);

        private int buttons;
        private long dx;
        private long dy;
        private long wheel;
        private long pan;
        private bool pending;

        public bool Pending { get { return pending; } }

        public void AddMotion(int x, int y)
        {
            dx += x;
            dy += y;
            pending = true;
        }

        public void AddScroll(int w, int p)
        {
            wheel += w;
            pan += p;
            pending = true;
        }

        /// <summary>Pending motion goes out with the old buttons, then one frame with the new ones.</summary>
        public void SetButtons(int b, MouseSink sink)
        {
            PushPending(sink);
            buttons = b & 0xFF;
            pending = true;
            PushPending(sink);
        }

        /// <summary>Clears everything including the buttons and accumulators.</summary>
        public void Reset()
        {
            buttons = 0;
            dx = 0;
            dy = 0;
            wheel = 0;
            pan = 0;
            pending = false;
        }

        /// <summary>Drops only the pending flag; the accumulators stay (spec 08 open point 4).</summary>
        public void ClearPendingFlag()
        {
            pending = false;
        }

        public void PushPending(MouseSink sink)
        {
            while (pending)
            {
                int x = Saturate(dx, 32767);
                int y = Saturate(dy, 32767);
                int w = Saturate(wheel, 127);
                int p = Saturate(pan, 127);
                byte[] frame = FrameWriter.MouseFrame(buttons, x, y, w, p);
                sink(frame, buttons, x, y, w, p);
                dx -= x;
                dy -= y;
                wheel -= w;
                pan -= p;
                pending = dx != 0 || dy != 0 || wheel != 0 || pan != 0;
            }
        }

        private static int Saturate(long v, int limit)
        {
            if (v > limit)
            {
                return limit;
            }
            if (v < -limit)
            {
                return -limit;
            }
            return (int)v;
        }
    }
}
