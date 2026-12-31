using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.IO.Ports;
using System.Linq;
using System.Threading;

namespace WatchLink
{
    // 仅接收从主 Flash 首地址启动的 U575RI 应用。先完整解析到内存，再允许确认擦写。
    internal sealed class FirmwareImage
    {
        internal const int PageSize = 8192, Base = 0x08000000, Capacity = 0x200000;
        internal readonly SortedDictionary<int,byte[]> Pages = new SortedDictionary<int,byte[]>();
        internal int Size {get; private set;}
        internal static FirmwareImage Load(string path) => Parse(File.ReadLines(path));
        internal static FirmwareImage Parse(IEnumerable<string> lines)
        {
            var image = new FirmwareImage();
            var seen = new bool[Capacity];
            long upper = 0;
            int line = 0;
            bool eof = false;
            foreach (string raw in lines)
            {
                ++line;
                string s = raw.Trim();
                if (s.Length == 0) continue;
                if (eof || s.Length < 11 || s.Length > 521 || s[0] != ':' || s.Length % 2 != 1)
                    throw new InvalidDataException($"第 {line} 行 HEX 格式不正确。");
                byte[] b = new byte[s.Length/2];
                int sum = 0;
                for (int i=0; i<b.Length; i++)
                {
                    if (!byte.TryParse(s.Substring(i*2+1,2), NumberStyles.AllowHexSpecifier, CultureInfo.InvariantCulture, out b[i]))
                        throw new InvalidDataException($"第 {line} 行有非法字符。");
                    sum += b[i];
                }
                int n=b[0], offset=(b[1]<<8)|b[2];
                if (n+5 != b.Length || (sum & 255) != 0)
                    throw new InvalidDataException($"第 {line} 行长度或校验和不符。");
                if (b[3] == 0)
                {
                    long start = upper + offset - Base;
                    if (start<0 || start+n>Capacity || offset+n>65536)
                        throw new InvalidDataException($"第 {line} 行地址超出 STM32U575RI 主 Flash。");
                    for (int i=0; i<n; ++i)
                    {
                        int index = (int)start+i, page=index/PageSize;
                        if (seen[index]) throw new InvalidDataException($"第 {line} 行出现重叠地址。");
                        if (!image.Pages.TryGetValue(page, out byte[] buf))
                        {
                            buf=Enumerable.Repeat((byte)0xff,PageSize).ToArray();
                            image.Pages.Add(page,buf);
                        }
                        buf[index%PageSize]=b[4+i]; seen[index]=true; ++image.Size;
                    }
                }
                else if (b[3]==1 && offset==0 && n==0) eof=true;
                else if ((b[3]==2 || b[3]==4) && offset==0 && n==2)
                    upper=((long)b[4]*256+b[5]) << (b[3]==4 ? 16 : 4);
                else if ((b[3]!=3 && b[3]!=5) || offset!=0 || n!=4)
                    throw new InvalidDataException($"第 {line} 行包含不支持的记录。");
            }
            if (!eof || !seen.Take(8).All(x=>x))
                throw new InvalidDataException("HEX 缺少结束标志或 0x08000000 起始向量。");
            uint sp=BitConverter.ToUInt32(image.Pages[0],0);
            uint reset=BitConverter.ToUInt32(image.Pages[0],4);
            if (sp<=0x20000000 || sp>0x200C0000 || (sp&3)!=0 ||
                (reset&1)==0 || reset<Base || reset>=Base+Capacity || !seen[(reset&~1u)-Base])
                throw new InvalidDataException("初始栈或复位向量不符合 STM32U575RI 非安全应用布局。");
            return image;
        }
    }

    internal interface IWire
    {
        void Write(byte[] b);
        byte[] Read(int length);
    }

    internal sealed class BootPort : IWire, IDisposable
    {
        private readonly SerialPort port;
        internal BootPort(string name)
        {
            port = new SerialPort(name,115200,Parity.Even,8,StopBits.One)
                { ReadTimeout=4000, WriteTimeout=2000, ParityReplace=0, Handshake=Handshake.None };
            try { port.Open(); Thread.Sleep(70); port.DiscardInBuffer(); }
            catch { port.Dispose(); throw; }
        }
        public void Write(byte[] b) => port.Write(b,0,b.Length);
        public byte[] Read(int n)
        {
            byte[] data=new byte[n];
            for (int i=0; i<n;) i+=port.Read(data,i,n-i);
            return data;
        }
        public void Dispose() => port.Dispose();
    }

    // ST AN3155。仅使用 Get、Get ID、Read、Write、Extended Erase。
    internal sealed class Programmer
    {
        private readonly IWire wire;
        private string stage;
        internal Programmer(IWire port) {wire=port;}
        private void Ack()
        {
            int b = wire.Read(1)[0];
            if (b!=0x79) throw new IOException($"{stage}失败，收到 0x{b:X2}。请检查 BOOT、串口及写保护状态。");
        }
        private void Command(byte cmd)
        {
            wire.Write(new byte[]{cmd,(byte)~cmd});
            Ack();
        }
        private byte[] Info(byte cmd)
        {
            Command(cmd);
            int n = wire.Read(1)[0]+1;
            byte[] result=wire.Read(n);
            Ack();
            return result;
        }
        private void SendChecked(params byte[] bytes)
        {
            byte[] b=new byte[bytes.Length+1];
            bytes.CopyTo(b,0);
            for (int i=0;i<bytes.Length;i++) b[bytes.Length]^=bytes[i];
            wire.Write(b);
            Ack();
        }
        private void Address(int addr) => SendChecked((byte)(addr>>24),(byte)(addr>>16),(byte)(addr>>8),(byte)addr);
        private byte[] ReadBlock(int address)
        {
            Command(0x11);
            Address(address);
            wire.Write(new byte[]{0xff,0x00});
            Ack();
            return wire.Read(256);
        }
        private void WriteBlock(int address, byte[] page, int offset)
        {
            Command(0x31);
            Address(address);
            byte[] packet=new byte[257];
            packet[0]=0xff;
            Buffer.BlockCopy(page,offset,packet,1,256);
            SendChecked(packet);
        }

        internal void Run(FirmwareImage image, Action<int,string> progress)
        {
            try
            {
                stage="连接系统 Bootloader";
                progress(0,stage);
                wire.Write(new byte[]{0x7f});
                Ack();
                stage="读取支持的命令";
                byte[] cmds=Info(0x00).Skip(1).ToArray();
                foreach(byte cmd in new byte[]{2,0x11,0x31,0x44})
                    if (!cmds.Contains(cmd)) throw new IOException($"芯片未开放 0x{cmd:X2} 命令，已停止。");
                stage="检查芯片型号";
                byte[] id=Info(2);
                if (id.Length!=2 || id[0]!=4 || id[1]!=0x82)
                    throw new IOException("芯片 ID 不属于 STM32U575/585 系列，已停止。");
                stage="检查 Flash 可读性";
                ReadBlock(FirmwareImage.Base);
                int done=0,total=image.Pages.Count;
                // 每次只擦一页。按 256 字节（16 个四字）写入，跳过空块。最后写启动向量页。
                foreach(var item in image.Pages.OrderBy(x=>x.Key==0 ? int.MaxValue : x.Key))
                {
                    int page=item.Key, addr=FirmwareImage.Base+page*FirmwareImage.PageSize;
                    stage=$"擦除第 {page} 页";
                    progress(done*100/total,stage);
                    Command(0x44);
                    SendChecked(0,0,(byte)(page>>8),(byte)page);
                    stage=$"写入第 {page} 页";
                    progress(done*100/total,stage);
                    for(int off=FirmwareImage.PageSize-256;off>=0;off-=256)
                    {
                        int i=0;
                        while(i<256 && item.Value[off+i]==0xff) ++i;
                        if(i<256) WriteBlock(addr+off,item.Value,off);
                    }
                    stage=$"校验第 {page} 页";
                    progress((done*100+60)/total,stage);
                    for(int off=0;off<FirmwareImage.PageSize;off+=256)
                    {
                        byte[] actual=ReadBlock(addr+off);
                        for(int i=0;i<256;i++) if(actual[i]!=item.Value[off+i])
                            throw new IOException($"回读不一致，地址 0x{addr+off+i:X8}。已停止。");
                    }
                    ++done;
                }
                progress(100,"写入及回读校验完成");
            }
            catch (TimeoutException ex)
            {
                throw new IOException(stage+"超时。按住 BOOT，按下并松开 RESET，再松开 BOOT 后重试。",ex);
            }
        }
    }
}
