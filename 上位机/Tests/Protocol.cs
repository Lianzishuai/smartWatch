using System;
using System.IO;
using System.Collections.Generic;
using System.Diagnostics;
using System.Linq;
using WatchLink;

class Test
{
    static void Check(bool ok) { if(!ok) throw new Exception("Assertion failed."); }
    static void Reject(Action a) {
        try { a(); } catch(InvalidDataException){ return; } catch(IOException){return;}
        throw new Exception("Expected rejection");
    }
    // 独立模拟串口引导程序，检查命令互补、地址、XOR、擦除和写入顺序。
    class Rom : IWire
    {
        Queue<byte> q=new Queue<byte>();
        public byte[] data=new byte[0x200000];
        public int erased,writes,reads;
        public bool wrongId,corrupt;
        int pending=-1,addr=-1;
        void Push(params byte[] b) {foreach(byte v in b) q.Enqueue(v);}
        public byte[] Read(int count) {return Enumerable.Range(0,count).Select(x=>q.Dequeue()).ToArray();}
        public void Write(byte[] b)
        {
            Check(q.Count==0);
            if (b.Length==1) { Check(b[0]==127); Push(121);return; }
            if(pending<0)
            {
                Check(b.Length==2 && (b[0]^b[1])==255);
                Push(121);
                if(b[0]==0) Push(5,0x31,0,2,0x11,0x31,0x44,121);
                else if(b[0]==2) Push(1,4,(byte)(wrongId?0x83:0x82),121);
                else {pending=b[0];addr=-1;}
                return;
            }
            if (pending==0x11 && addr>=0) {
                Check(b.SequenceEqual(new byte[]{255,0}));
                Push(121);
                for (int i=0;i<256;i++) q.Enqueue((byte)(data[addr+i]^(corrupt && i==1 ? 1:0)));
                ++reads; pending=-1; return;
            }
            Check(b.Aggregate(0,(x,y)=>x^y)==0);
            if(pending==0x44) {
                Check(b.Length==5 && b[0]==0 && b[1]==0);
                int start=(b[2]*256+b[3])*8192;
                for(int i=0;i<8192;i++)data[start+i]=255;
                ++erased;pending=-1;
            }
            else if(addr<0) {
                Check(b.Length==5 && b[0]==8);
                addr=(b[1]<<16)|(b[2]<<8)|b[3];
                Check(addr%256==0);
            } else {
                Check(pending==0x31 && b.Length==258 && b[0]==255);
                for(int i=0;i<256;i++) {Check(data[addr+i]==255);data[addr+i]=b[i+1];}
                ++writes;pending=-1;
            }
            Push(121);
        }
    }
    static void Main()
    {
        var bad=Packet.Make(4,99);bad[6]^=1;
        File.WriteAllBytes("connect.cmd",new byte[]{0x11,0xa5,0x00}.Concat(Packet.Make(1)).Concat(bad).ToArray());
        File.WriteAllBytes("click.cmd",Packet.Pointer(160,126,true).Concat(Packet.Pointer(160,126,false)).ToArray());
        File.WriteAllBytes("press.cmd",Packet.Pointer(177,187,true));
        File.WriteAllBytes("move.cmd",Packet.Pointer(71,187,true));
        File.WriteAllBytes("release.cmd",Packet.Pointer(71,187,false));
        File.WriteAllBytes("dim.cmd",Packet.Heartbeat(true,true,true).Concat(Packet.Make(4,42)).ToArray());
        var p=Process.Start(new ProcessStartInfo("screen.exe") {UseShellExecute=false,CreateNoWindow=true});p.WaitForExit();Check(p.ExitCode==0);
        var m=new Mirror();var rng=new Random(25);
        foreach(var file in new[]{"first","click","drag","dim","touch","raw"}) {
            byte[] bytes=File.ReadAllBytes(file+".bin"),lcd=File.ReadAllBytes(file+".lcd");
            for(int i=0,n;i<bytes.Length;i+=n) {
                n=Math.Min(bytes.Length-i,rng.Next(1,98));
                var chunk=new byte[n]; Buffer.BlockCopy(bytes,i,chunk,0,n);
                m.Feed(chunk,n);
            }
            Check(m.Ready && m.Memory==null && m.Cpu==null);
            for(int i=0;i<lcd.Length;i++) Check(lcd[i]==m.Pixels[i^1]);
            Console.WriteLine(file+" 76800/76800 pixels OK");
        }
        Check(m.Brightness==42);
        var damaged=File.ReadAllBytes("first.bin");damaged[50]^=8;
        m.Feed(damaged,damaged.Length);Check(m.Resync && !m.Ready);
        var repair=File.ReadAllBytes("first.bin");m.Feed(repair,repair.Length);Check(m.Ready);
        var missed=Packet.Make(0x81,1,75,0,151);m.Feed(missed,missed.Length);Check(m.Resync);
        Console.WriteLine("CRC, lost tile, full refresh recovery OK");
        var path="../WatchLink_U575.hex";
        var image=FirmwareImage.Load(path);
        var lines=File.ReadAllLines(path);
        Reject(()=>FirmwareImage.Parse(lines.Take(lines.Length-1)));
        lines[1]=lines[1].Substring(0,10)+"F"+lines[1].Substring(11);
        Reject(()=>FirmwareImage.Parse(lines));
        Reject(()=>FirmwareImage.Parse(new[]{":020000041FFFDC",":0100000000FF",":00000001FF"}));
        var rom=new Rom();
        int last=-1;
        new Programmer(rom).Run(image,(value,label)=>{Check(value>=last);last=value;});
        Check(last==100 && rom.erased==image.Pages.Count);
        foreach(var page in image.Pages)
            for (int i=0;i<8192;i++) Check(rom.data[page.Key*8192+i]==page.Value[i]);
        Console.WriteLine($"ROM: {image.Size} bytes, {rom.erased} pages, {rom.writes} writes, {rom.reads} reads OK");
        rom=new Rom{wrongId=true};
        Reject(()=>new Programmer(rom).Run(image,(v,s)=>{})); Check(rom.erased==0);
        rom=new Rom{corrupt=true};
        Reject(()=>new Programmer(rom).Run(image,(v,s)=>{})); Check(rom.erased==1);
        Console.WriteLine("HEX validation, wrong ID, verify failure OK");
    }
}
