using System;
using System.Linq;
using System.Collections.Generic;

namespace WatchLink
{
    // 固件与上位机共用的帧格式。CRC 保护类型、长度、载荷，帧头不参与。
    internal static class Packet
    {
        internal static ushort Crc(IList<byte> a, int offset, int size)
        {
            ushort c = 0xffff;
            for (int i = offset; i < offset + size; ++i)
            {
                c ^= (ushort)(a[i] << 8);
                for (int bit = 0; bit < 8; ++bit)
                    c = (ushort)(((c & 0x8000) == 0) ? c << 1 : (c << 1) ^ 0x1021);
            }
            return c;
        }

        internal static byte[] Make(byte kind, params byte[] data)
        {
            var b = new byte[data.Length + 7];
            b[0] = 0xa5; b[1] = 0x5a; b[2] = kind;
            b[3] = (byte)data.Length; b[4] = (byte)(data.Length >> 8);
            data.CopyTo(b, 5);
            ushort crc = Crc(b, 2, data.Length + 3);
            b[b.Length - 2] = (byte)crc; b[b.Length - 1] = (byte)(crc >> 8);
            return b;
        }

        // Optional queries use the same write as the existing heartbeat.
        internal static byte[] Heartbeat(bool memory, bool cpu=false, bool tasks=false)
        {
            var output=new List<byte>(21);
            output.AddRange(Make(2));
            if(tasks) { output.AddRange(Make(9)); output.AddRange(Make(8)); }
            if(memory) output.AddRange(Make(6));
            if(cpu) output.AddRange(Make(7));
            return output.ToArray();
        }

        internal static byte[] Pointer(int x, int y, bool pressed) =>
            Make(3, (byte)(pressed ? 1 : 0), (byte)x, (byte)(x >> 8), (byte)y, (byte)(y >> 8));
    }

    internal sealed class TaskSnapshot
    {
        internal sealed class Entry
        {
            internal uint Id, Elapsed, Size, Low;
            internal uint? CurrentBytes;
            internal int Priority, State, Kind;
            internal bool Idle;
            internal string Name;
        }
        internal readonly List<Entry> Rows=new List<Entry>();
        internal readonly MemorySample Pools=new MemorySample();
        internal readonly CpuSample Cpu=new CpuSample();
        internal string Protection;
        internal uint Total, Retired;
        internal int Limit;
        internal bool Overflow;
        internal static TaskSnapshot Parse(IList<byte> b,int p,int n)
        {
            if(n<40 || b[p]!=1) return null;
            int flags=b[p+1], count=b[p+2], limit=b[p+3], status=flags & ~24;
            if(limit<1 || limit>24 || count>limit || n!=40+40*count ||
                (status!=1 && status!=2 && status!=4 && status!=32)) return null;
            uint Read(int k) {
                int q=p+k;
                return (uint)(b[q] | b[q+1]<<8 | b[q+2]<<16 | b[q+3]<<24);
            }
            var s=new TaskSnapshot {Total=Read(12), Limit=limit, Retired=Read(8), Overflow=status==4};
            if(s.Overflow ? count!=0 : count!=s.Total) return null;
            s.Cpu.State=(byte)(status==1?1:status==2?0:2);
            s.Cpu.Interval=Read(4);
            for(int i=0;i<2;i++) {
                if((flags&(8<<i))==0) continue;
                var m=new MemorySample.Meter {Capacity=Read(16+12*i),Free=Read(20+12*i),Extra=Read(24+12*i)};
                if(m.Capacity==0 || m.Free>m.Capacity || m.Extra>m.Free) return null;
                s.Pools.Rows[i]=m;
            }
            var ids=new HashSet<uint>();
            ulong sum=s.Retired;
            int idle=0;
            for(int i=0;i<count;i++)
            {
                int k=40+40*i,q=p+k;
                var row=new Entry {Id=Read(k),Elapsed=Read(k+4),Size=Read(k+8),Low=Read(k+12),
                    Priority=b[q+16]|b[q+17]<<8, State=b[q+18], Kind=b[q+19]&3, Idle=(b[q+19]&4)!=0};
                if(!ids.Add(row.Id) || row.State>5 || row.Kind>2 || b[q+19]>7 ||
                    (row.Size!=0 && row.Low>row.Size)) return null;
                var name=new List<byte>(20);
                for(int j=0;j<20 && b[q+20+j]!=0;j++) name.Add(b[q+20+j]);
                // v1 任务名以零结束，短名称的尾部可附带栈快照。旧固件填零。
                if(name.Count<16 && b[q+36]==0xA5 && row.Size>0) {
                    uint used=Read(k+36)>>8;
                    if(used<=row.Size && (used & 3u)==0) row.CurrentBytes=used;
                }
                row.Name=System.Text.Encoding.UTF8.GetString(name.ToArray()).Replace("\r"," ").Replace("\n"," ").Replace("\t"," ");
                if(row.Name.Length==0) row.Name="(未命名)";
                if(row.Idle) {
                    idle++;
                    if(status==1) s.Cpu.Percent[2]=100.0*row.Elapsed/s.Cpu.Interval;
                }
                sum+=row.Elapsed;
                s.Rows.Add(row);
            }
            if(status==1 && (idle!=1 || s.Cpu.Interval<200000 || s.Cpu.Interval>4550000 || sum!=s.Cpu.Interval)) return null;
            return s;
        }
    }

    internal sealed class CpuSample
    {
        internal byte State;
        internal uint Interval;
        internal readonly double[] Percent=new double[4];
        internal double Busy => 100.0-Percent[2]; // LVGL, WatchLink, idle, timer
        internal static CpuSample Parse(IList<byte> data,int pos,int n)
        {
            if(n!=22 || data[pos]!=1 || data[pos+1]>2) return null;
            var cpu=new CpuSample {State=data[pos+1]};
            if(cpu.State!=1) return cpu;
            pos+=2;
            uint Read()
            {
                uint v=(uint)(data[pos] | data[pos+1]<<8 | data[pos+2]<<16 | data[pos+3]<<24);
                pos+=4;
                return v;
            }
            cpu.Interval=Read();
            if(cpu.Interval<850000 || cpu.Interval>4550000) return null;
            ulong sum=0;
            for(int i=0;i<4;i++)
            {
                uint elapsed=Read();
                sum+=elapsed;
                cpu.Percent[i]=100.0*elapsed/cpu.Interval;
            }
            return sum==cpu.Interval ? cpu : null;
        }
    }

    // Optional v1 memory snapshot. All fields are little-endian byte counts.
    internal sealed class MemorySample
    {
        internal sealed class Meter
        {
            public uint Capacity, Free, Extra;
            public uint Used => Capacity - Free;
        }
        internal readonly Meter[] Rows = new Meter[6];

        internal static MemorySample Parse(IList<byte> data, int pos, int n)
        {
            if (n != 58 || data[pos] != 1 || (data[pos+1] & 0xc0) != 0) return null;
            int flags = data[pos+1];
            pos += 2;
            uint Read()
            {
                uint v=(uint)(data[pos] | data[pos+1]<<8 | data[pos+2]<<16 | data[pos+3]<<24);
                pos+=4;
                return v;
            }
            var sample=new MemorySample();
            for(int i=0;i<sample.Rows.Length;i++)
            {
                uint total=Read(), free=Read(), extra=i<2 ? Read() : 0;
                if ((flags & (1<<i)) == 0) continue;
                if(total==0 || free>total || extra>free) return null;
                sample.Rows[i]=new Meter {Capacity=total,Free=free,Extra=extra};
            }
            return sample;
        }
    }

    // 在界面线程解析，按块更新 WPF Bgr565 位图。全屏同步完成前不接受鼠标操作。
    internal sealed class Mirror
    {
        internal const int Width = 320, Height = 240, Tiles = 150;
        internal readonly byte[] Pixels = new byte[Width * Height * 2];
        internal int Received {get; private set;}
        internal bool Ready => Received == Tiles && !Resync;
        internal bool Resync { get; private set; }
        internal bool Changed { get; set; }
        internal int Brightness { get; private set; } = -1;
        internal int ValidPackets { get; private set; }
        internal MemorySample Memory { get; private set; }
        internal CpuSample Cpu { get; private set; }
        internal TaskSnapshot Tasks { get; private set; }
        private string pendingProtection;
        private static string ReadProtection(IList<byte> b,int p,int n)
        {
            if(n!=20 || b[p]!=1 || b[p+1]>1 || b[p+2]>6 || b[p+3]>63 || b[p+19]!=0) return null;
            string status=b[p+1]==1 ? "独立看门狗已启用" : "独立看门狗未启用";
            int reason=b[p+2];
            if(reason==0) return status+"  ·  暂无故障记录";
            string[] reasons={"","看门狗超时","任务栈溢出","FreeRTOS 堆申请失败","LVGL 断言","FreeRTOS 断言","HardFault"};
            var names=new List<string>();
            if(reason==1) {
                string[] units={"taskLVGL","taskMotion","taskHealth","taskEnvironment","taskClock","taskWatchLink"};
                for(int i=0;i<units.Length;i++) if((b[p+3] & (1<<i))!=0) names.Add(units[i]);
                if(System.Text.Encoding.ASCII.GetString(b.Skip(p+4).Take(8).ToArray())=="taskI2C\0") names.Add("taskI2C");
            } else {
                var chars=new List<byte>();
                for(int i=4;i<19 && b[p+i]!=0;i++) chars.Add(b[p+i]);
                if(chars.Count!=0) names.Add(System.Text.Encoding.UTF8.GetString(chars.ToArray()).Replace("\n"," ").Replace("\r"," "));
            }
            return status+"  ·  最近故障  "+reasons[reason]+(names.Count==0 ? "" :
                (reason==1 ? "，上次检查未报到  " : "  ")+string.Join("、",names));
        }
        private readonly bool taskOnly;
        internal Mirror(bool taskOnly=false) { this.taskOnly=taskOnly; }
        private int expected = -1;
        private readonly List<byte> fifo = new List<byte>(8192);
        private readonly byte[] tile = new byte[1024];

        internal void Feed(byte[] data, int count)
        {
            for (int i = 0; i < count; ++i) fifo.Add(data[i]);
            int p = 0;
            while (fifo.Count - p >= 5)
            {
                if (fifo[p] != 0xa5 || fifo[p+1] != 0x5a) { ++p; continue; }
                int n = fifo[p+3] | fifo[p+4] << 8;
                if (n > 1027) { ++p; Resync = true; continue; }
                if (fifo.Count - p < n + 7) break;
                if (Packet.Crc(fifo, p+2, n+3) != (fifo[p+5+n] | fifo[p+6+n] << 8))
                { ++p; Resync = true; continue; }
                // A telemetry frame is not a tile or heartbeat. It cannot complete
                // a sync, reset the tile sequence, or keep a dead mirror online.
                if(fifo[p+2]==0x86) {
                    if(taskOnly || Ready) pendingProtection=ReadProtection(fifo,p+5,n);
                }
                else if(fifo[p+2]==0x85) {
                    if(taskOnly || Ready) {
                        var next=TaskSnapshot.Parse(fifo,p+5,n);
                        if(next!=null) { next.Protection=pendingProtection; Tasks=next; }
                        pendingProtection=null;
                    }
                }
                else if(taskOnly) { /* passive monitor ignores unrelated traffic */ }
                else if (fifo[p+2] == 0x83) {
                    if (Ready) Memory = MemorySample.Parse(fifo,p+5,n) ?? Memory;
                }
                else if (fifo[p+2] == 0x84) {
                    if (Ready) Cpu = CpuSample.Parse(fifo,p+5,n) ?? Cpu;
                }
                else if (Accept(fifo[p+2], p+5, n)) ValidPackets++;
                else Resync = true;
                p += n + 7;
            }
            if (p != 0) fifo.RemoveRange(0, p);
        }

        private bool Accept(int kind, int p, int n)
        {
            if (kind == 0x81 && n == 4 && fifo[p] == 1 && fifo[p+1] <= 100)
            {
                if (fifo[p+2] == 1)
                {
                    Memory = null;
                    Cpu = null;
                    Tasks = null; pendingProtection=null;
                    Received = expected = 0;
                    Resync = false;
                    Array.Clear(Pixels, 0, Pixels.Length);
                }
                if (fifo[p+3] != expected) return false;
                Brightness = fifo[p+1];
                return true;
            }
            if (Resync || kind != 0x82 || n < 6 || fifo[p] != expected) return false;
            int id = fifo[p+1], encoding = fifo[p+2], end = p + n;
            if (id >= Tiles || (Received < Tiles && id != Received)) return false;
            p += 3;
            if (encoding == 0 && n == 1027)
            {
                for (int i = 0; i < 1024; i += 2) {
                    tile[i] = fifo[p+i+1]; tile[i+1] = fifo[p+i];
                }
            }
            else if (encoding == 1 && n % 3 == 0)
            {
                int k = 0;
                while (p < end)
                {
                    int run = fifo[p++];
                    if (run == 0 || k + run * 2 > tile.Length) return false;
                    byte hi = fifo[p++], lo = fifo[p++];
                    for (int j = 0; j < run; ++j) { tile[k++] = lo; tile[k++] = hi; }
                }
                if (k != tile.Length) return false;
            }
            else return false;
            int start = id / 10 * 16 * Width * 2 + id % 10 * 64;
            for (int row = 0; row < 16; row++)
                Buffer.BlockCopy(tile, row*64, Pixels, start+row*Width*2, 64);
            expected = (expected + 1) & 255;
            if (Received < Tiles) Received++;
            Changed = true;
            return true;
        }
    }
}
