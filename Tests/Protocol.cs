using System;
using System.IO;
using System.Collections.Generic;
using System.Diagnostics;
using System.Linq;
using WatchLink;

class Protocol {
    static BinaryWriter script;
    static List<string> names=new List<string>();
    static List<int[]> expected=new List<int[]>();
    static void Check(bool ok,string why="ROM") { if(!ok) throw new Exception(why); }
    static void Send(byte[] packet) {
        script.Write((byte)1);script.Write((byte)packet.Length);script.Write(packet);
    }
    static void Wait(int ms) { script.Write((byte)3);script.Write((ushort)ms); }
    static void Point(int x,int y,bool down,bool local=false) {
        if(local) {
            script.Write((byte)2);script.Write(down);script.Write((ushort)x);script.Write((byte)y);
        } else Send(Packet.Pointer(x,y,down));
        Wait(70);
    }
    static void Tap(int x,int y,bool local=false) {
        Point(x,y,true,local);Point(x,y,false,local);
    }
    static void Snap(string name,int page,int run=0,int light=65,int auto=0,int vib=1,int log=0) {
        names.Add(name);expected.Add(new[]{page,run,light,auto,vib,log});script.Write((byte)4);
    }
    static void Swipe(bool local) {
        Point(240,112,true,local);Point(90,110,true,local);Point(90,110,false,local);
    }
    static void Input(byte mode){script.Write((byte)5);script.Write(mode);}
    static void RunFor(int ms){
        while(ms>0) {Send(Packet.Make(2));Wait(Math.Min(ms,750));ms-=750;}
    }
    static void Scenario() {
        Send(Packet.Make(1));Wait(240);
        Snap("home",0);
        Wait(1030);Snap("second",0);
        Tap(163,204,true);Snap("sport",1);
        Tap(254,127,true);Snap("vibeOff",1,0,65,0,0);
        Tap(250,128);Tap(180,188);Snap("vibration",2,1);
        Input(1); RunFor(4400);
        Snap("active",2,1);
        Tap(80,189);Snap("paused",2,2);
        Wait(1250);Snap("still",2,2);
        Tap(80,189,true);Wait(1250);Snap("resumed",2,1);
        Tap(230,181);Input(2);Snap("summary",2,3);
        Tap(150,190);Snap("finished",0);
        Tap(230,145);Snap("oxygen",3);
        Tap(225,195,true);Snap("measuring",3);
        RunFor(7400);Snap("measured",3);
        Input(15);RunFor(1100);Snap("held",3);
        Tap(20,20);Snap("heldHome",0);RunFor(1900);Snap("expiredHome",0);
        Tap(230,145);Snap("expired",3);
        Input(16);RunFor(8200);Snap("restabilized",3);
        Input(11);Wait(110);Snap("overflow",3);
        Input(5);Wait(120);Snap("removed",3);
        Tap(20,20);Snap("homeFingerOff",0);Tap(230,145);
        Input(6);RunFor(800);Snap("acquiring",3);RunFor(6610);Snap("recovered",3);
        Tap(20,20);Tap(246,66);Snap("env",4);
        Tap(239,111,true);RunFor(800);Snap("auto",4,0,30,1);
        Input(3);RunFor(4200);Snap("strong",4,0,100,1);Input(4);RunFor(5400);
        Snap("weak",4,0,15,1);
        Tap(259,111);Snap("manual",4,0,15);
        Tap(259,111);Input(13);Wait(320);Snap("lightLost",4,0,15);
        Input(14);RunFor(1240);Snap("lightBack",4,0,15);
        foreach(bool local in new[]{true,false}) {
            string tag=local?"touch":"mouse";
            for(int i=0;i<3;i++){
                Send(Packet.Make(2)); // 本地拖动期间电脑仍会定期发送心跳
                Point(28,201,true,local);
                for(int k=1;k<=10;k++){
                    Point(28+(264*k+5)/10,201,true,local);
                    if(i==0 && k%2==0) Snap(tag+k,4,0,k*10);
                }
                Point(160,201,true,local);Point(160,201,false,local);
                Snap(tag+"Up"+i,4,0,50);
            }
        }
        Send(Packet.Pointer(28,201,true));
        for(int x=29;x<=292;x+=12) {Send(Packet.Pointer(x,201,true)); Wait(16);}
        Send(Packet.Pointer(292,201,false));Wait(180);Snap("fastDrag",4,0,100);
        Send(Packet.Pointer(292,201,true));
        Send(Packet.Pointer(89,201,true));
        Send(Packet.Pointer(28,201,false)); Wait(250);Snap("burstRelease",4,0,0);
        Send(Packet.Make(4,65));Wait(120);Snap("backlightOn",4);
        Tap(250,108);Send(Packet.Make(4,42));Wait(150);Snap("desktop",4,0,42);
        Point(94,201,true);Wait(630);Snap("lostRelease",4,0,25);
        Send(Packet.Pointer(160,201,true));Wait(130);Send(Packet.Make(5));Wait(160);
        Tap(24,21,true);Send(Packet.Make(1));Wait(370);Snap("reconnected",0,0,50);
        Send(Packet.Make(4,25));Wait(100);
        Tap(248,66,true);Tap(24,21,true);Snap("touchReturn",0,0,25);
        Tap(76,90,true);Snap("time",5,0,25);
        Tap(150,195);Snap("syncing",5,0,25);
        RunFor(2400);Snap("synced",5,0,25);
        Input(7);Wait(200);Snap("disconnected",5,0,25);
        RunFor(4670);Snap("retryWait",5,0,25);
        RunFor(300);Snap("autoJoined",5,0,25);
        RunFor(2300);Snap("restored",5,0,25);
        Tap(22,22);Tap(191,22);Snap("log",0,0,25,0,1,1);
        Send(Packet.Make(4,65));Wait(620);Snap("logUpdate",0,0,65,0,1,1);
        Point(130,180,true,true);Point(130,87,true,true);Point(130,87,false,true);
        Snap("logOlder",0,0,65,0,1,1);
        Send(Packet.Make(4,64));Wait(200);Snap("logAnchored",0,0,64,0,1,1);
        Point(287,90,true);Point(287,198,true);Point(287,198,false);
        Snap("logBottom",0,0,64,0,1,1);
        Point(287,190,true);Point(287,77,true);Point(287,77,false);
        Snap("logLatest",0,0,64,0,1,1);
        for(int j=0;j<66;j++){Send(Packet.Make(4,(byte)(64+j%2)));Wait(65);}
        Tap(287,195);Snap("logWrapped",0,0,65,0,1,1);
        Tap(265,43,true);Snap("closed",0);
        Tap(280,20);Snap("logReopen",0,0,65,0,1,1);Tap(265,43);
        Swipe(false);Snap("swiped",1);
        Swipe(true);Snap("localSwipe",3);
        Send(Packet.Make(1));Wait(250);Snap("resync",3);
        Tap(21,22);Tap(151,198);Tap(250,129);Tap(140,193);Snap("silent",2,1,65,0,0);
        Tap(21,22);Snap("background",0,1,65,0,0);
        Tap(147,203);Snap("reopen",2,1,65,0,0);
        Tap(21,22);Input(8);RunFor(1800);Snap("offline",0,1,65,0,0);
        Input(9);RunFor(9000);Snap("online",0,1,65,0,0);
        Input(1);RunFor(1900);Input(2);Wait(300);Snap("beforeMidnight",0,1,65,0,0);
        Input(10);Wait(350);Snap("midnight",0,1,65,0,0);
        Input(12);Wait(350);Snap("noCalendar",0,1,65,0,0);
        Tap(104,120);Snap("awaitingTime",5,1,65,0,0);
        Tap(147,197);RunFor(2700);Snap("firstSync",5,1,65,0,0);
        Input(12);Input(17);Wait(350);Tap(147,197);Wait(650);Snap("badNtp",5,1,65,0,0);
        Input(18);Tap(147,197);Wait(650);Snap("udpSync",5,1,65,0,0);
        Tap(22,22);Snap("udpHome",0,1,65,0,0);
        Send(Packet.Heartbeat(true,true,true));Wait(180);Snap("monitorBase",0,1,65,0,0);
        RunFor(1320);Send(Packet.Heartbeat(true,true,true));Wait(180);Snap("monitorLive",0,1,65,0,0);
    }
    class Rom : IWire
    {
        Queue<byte> q=new Queue<byte>();
        public byte[] data=new byte[0x200000];
        public int erased,writes,reads;
        public bool wrongId=false,corrupt=false;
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
    static int Main() {
        try { Verify(); return 0; }
        catch(Exception e) { Console.WriteLine(e); return 1; }
    }
    static void Verify() {
        // 独立构造阈值边界与看门狗记录，交给 WPF 自动化回放。
        foreach (int free in new[]{201,200,100}) {
            byte[] body=new byte[40], guard=new byte[20];
            body[0]=1;body[1]=2|8|16;body[3]=24;
            for(int pool=16;pool<=28;pool+=12) {
                BitConverter.GetBytes(1000).CopyTo(body,pool);
                BitConverter.GetBytes(free).CopyTo(body,pool+4);
            }
            guard[0]=guard[1]=1;
            if(free==100) {guard[2]=1;guard[3]=16;}
            File.WriteAllBytes("guard"+free+".task",Packet.Make(0x86,guard).Concat(Packet.Make(0x85,body)).ToArray());
        }
        // 验证旧六位任务掩码和扩展总线名称可同时解码。
        var probe=new Mirror(true);
        byte[] report=new byte[20];
        report[0]=report[1]=report[2]=1; report[3]=16;
        System.Text.Encoding.ASCII.GetBytes("taskI2C").CopyTo(report,4);
        var frame=Packet.Make(0x86,report).Concat(File.ReadAllBytes("guard100.task").Skip(Packet.Make(0x86,report).Length)).ToArray();
        probe.Feed(frame,frame.Length);
        Check(probe.Tasks!=null && probe.Tasks.Protection.Contains("taskI2C") && probe.Tasks.Protection.Contains("taskClock"),"I2C watchdog");
        var image=FirmwareImage.Load("../../MDK-ARM/smartWatch/smartWatch.hex");
        Console.WriteLine("WatchLink HEX accepted: "+image.Size+" bytes, "+image.Pages.Count+" pages");
        var rom=new Rom();
        new Programmer(rom).Run(image,(percent,status)=>{});
        Check(rom.erased==image.Pages.Count);
        foreach(var page in image.Pages) for(int i=0;i<8192;i++) Check(rom.data[page.Key*8192+i]==page.Value[i]);
        Console.WriteLine("Mock ROM readback OK: "+rom.erased+" pages, "+rom.writes+" writes, "+rom.reads+" reads");
        using(script=new BinaryWriter(File.Create("script.bin"))) Scenario();
        var p=Process.Start(new ProcessStartInfo("screen.exe") {UseShellExecute=false});
        p.WaitForExit();Check(p.ExitCode==0,"LVGL simulation failed");
        var m=new Mirror();var rng=new Random(25);
        var lines=File.ReadAllLines("states.txt");
        var bytes=File.ReadAllBytes("trace.bin");
        int pos=0,paused=0,day=0,session=0;
        for(int k=0;k<names.Count;k++){
            string name=names[k];
            int[] s=lines[k].Split(' ').Select(int.Parse).ToArray();
            Check(s.Skip(1).Take(6).SequenceEqual(expected[k]),name+" state "+lines[k]);
            int start=pos;
            while(pos<s[0]){
                int n=Math.Min(s[0]-pos,rng.Next(1,98));
                var chunk=new byte[n];Buffer.BlockCopy(bytes,pos,chunk,0,n);
                m.Feed(chunk,n);pos+=n;
            }
            Check(m.Ready && !m.Resync && m.Brightness==s[3],name+" protocol/brightness");
            byte[] lcd=File.ReadAllBytes("frame"+k.ToString("D2")+".lcd");
            for(int i=0;i<lcd.Length;i++) if(lcd[i]!=m.Pixels[i^1]) throw new Exception(name+" pixel "+(i/2));
            // 只检查 Wi-Fi 图标内部的实色像素，避开抗锯齿边缘。
            if(name=="home" || name=="time" || name=="disconnected" || name=="noCalendar" || name=="udpHome") {
                bool settings=name=="time" || name=="disconnected";
                int x=settings?78:276, y=settings?95:11;
                int expectedColor=(name=="disconnected" || name=="noCalendar") ? 0x6b2d : 0xb7e0;
                int matches=0;
                for(int row=0;row<20;row++) for(int col=0;col<32;col++) {
                    int offset=2*((y+row)*320+x+col);
                    if((m.Pixels[offset] | m.Pixels[offset+1]<<8)==expectedColor) matches++;
                }
                Check(matches>=80,name+" Wi-Fi icon color");
            }
            File.WriteAllBytes(name+".565",m.Pixels);
            if(name=="logOlder") Check(s[22]==3,name);
            if(name=="logAnchored") Check(s[22]==4,name);
            if(name=="logBottom") Check(s[22]==s[23]-4 && s[22]>4,name);
            if(name=="logLatest" || name=="logReopen") Check(s[22]==0,name);
            if(name=="logWrapped") Check(s[23]==64 && s[22]==60,name);
            if(name=="monitorBase" || name=="monitorLive") {
                File.WriteAllBytes(name+".task",bytes.Skip(start).Take(pos-start).ToArray());
                var t=m.Tasks;
                Check(t!=null && t.Total==10 && t.Rows.Count==10 && !t.Overflow,name+" count");
                Check(t.Rows.Count(r=>r.Idle)==1 && t.Rows.All(r=>r.Size>0 && r.Low<=r.Size),name+" stacks");
                Check(t.Rows.Single(r=>r.Name=="taskHealth").Size==6144 && t.Rows.Single(r=>r.Name=="Tmr Svc").Size==2048,name+" sizes");
                Check(t.Protection!=null && t.Protection.Contains("任务栈溢出") && t.Protection.Contains("taskHealth"),name+" protection");
                Check(t.Rows[9].Name=="taskI2C" && t.Rows[9].Size==2048,name+" I2C");
                Check(t.Rows[8].Name=="taskHeartbeat" && t.Rows[8].Size==1024 && t.Rows[8].CurrentBytes==160,name+" heartbeat");
                Check(t.Rows[0].CurrentBytes==(name=="monitorBase"?512u:768u) && t.Rows[0].Low==8352,name+" live vs peak");
                Check(t.Rows[7].CurrentBytes==null && t.Rows[6].Name=="taskEnvironment",name+" invalid SP and 15-byte name");
                Check(t.Pools.Rows[0].Capacity==65536 && t.Pools.Rows[1].Capacity>0,name+" pools");
                Check(t.Cpu.State==(name=="monitorBase"?0:1),name+" interval");
                if(name=="monitorLive") Check(t.Cpu.Percent[2]>0 && t.Cpu.Percent[2]<100,name+" idle");
            }
            if(name=="second") Check(pos>start && pos-start<12000 && !m.Pixels.SequenceEqual(File.ReadAllBytes("home.565")),name);
            if(name=="home") Check(s[10]==4521 && s[14]==75 && s[11]>90 && s.Skip(15).Take(5).All(t=>t==1),name);
            if(name=="vibration") Check(s[12]>0 && s[20]==1,name);
            if(name=="active") Check(s[10]==4521+s[13] && s[13]>2 && s[12]==0,name);
            if(name=="paused"){day=s[10];session=s[13];}
            if(name=="still") Check(s[10]>day && s[13]==session,name);
            if(name=="summary"){Check(s[13]>session && s[20]==1,name);day=s[10];}
            if(name=="overflow" || name=="removed") Check(s[11]==0 && s[14]==0,name);
            if(name=="held" || name=="heldHome") Check(s[21]==7 && s[11]>90 && s[14]==75,name);
            if(name=="expired" || name=="expiredHome") Check(s[21]==4 && s[11]==0 && s[14]==0,name);
            if(name=="acquiring") Check(s[21]==2 && s[11]==0 && s[14]==0,name);
            if(name=="restabilized" || name=="recovered") Check(s[11]>90 && s[14]==75,name);
            if(name=="disconnected") Check(s[18]==0 && s[19]==1,name);
            if(name=="retryWait") Check(s[18]==0 && s[8]==0,name);
            if(name=="autoJoined") Check(s[18]==1 && s[8]==1,name);
            if(name=="restored") Check(s[18]==1 && s[19]==1,name);
            if(name=="offline") Check(s.Skip(14).Take(4).All(t=>t==0) && s[11]==0 && s[10]==day,name);
            if(name=="online") Check(s.Skip(15).Take(5).All(t=>t==1) && s[11]>90 && s[10]==day,name);
            if(name=="lightLost" || name=="lightBack") Check(s[17]==(name=="lightLost"?0:1),name);
            if(name=="beforeMidnight"){session=s[13];Check(session>0 && s[10]==day+session,name);}
            if(name=="midnight") Check(s[10]==0 && s[13]==session && s[20]==1,name);
            if(name=="noCalendar" || name=="awaitingTime") Check(s[18]==0 && s[19]==0,name);
            if(name=="badNtp") Check(s[18]==1 && s[19]==0 && s[8]==0,name);
            if(name=="firstSync" || name=="udpSync" || name=="udpHome") Check(s[18]==1 && s[19]==1 && s[8]==0,name);
            if(name=="silent") Check(s[12]==0,name);
            if(name=="paused") paused=s[9];
            if(name=="still") Check(s[9]==paused && pos==start,name);
            if(name=="resumed") Check(s[9]>paused,name);
            if(name=="finished") Check(s[10]==day,name);
            if(name=="measuring") Check(s[7]>0,name);
            if(name=="measured") Check(s[7]==0 && s[11]>90 && s[14]==75,name);
            if(name=="syncing") Check(s[8]>0,name);
            if(name=="synced") Check(s[8]==0,name);
            Console.WriteLine(name+" 76800/76800 OK "+(pos-start)+" bytes, "+s[3]+"%");
        }
        var full=bytes.Take(int.Parse(lines[0].Split(' ')[0])).ToArray();
        var bad=(byte[])full.Clone();bad[50]^=8;
        m.Feed(bad,bad.Length);Check(m.Resync,"CRC");
        m.Feed(full,full.Length);Check(m.Ready,"full recovery");
        var missed=Packet.Make(0x81,1,65,0,151);
        m.Feed(missed,missed.Length);Check(m.Resync,"sequence gap");
        Console.WriteLine(names.Count+" checkpoints passed, CRC/sequence recovery OK");
    }
}
