using Microsoft.Win32;
using System;
using System.ComponentModel;
using System.Diagnostics;
using System.IO;
using System.IO.Ports;
using System.Linq;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Threading;

namespace WatchLink
{
    public partial class MainWindow : Window
    {
        private SerialPort port;
        private Mirror mirror = new Mirror();
        private readonly byte[] rx = new byte[8192];
        private readonly WriteableBitmap bitmap = new WriteableBitmap(320,240,96,96,PixelFormats.Bgr565,null);
        private readonly Stopwatch time = Stopwatch.StartNew();
        private readonly DispatcherTimer timer = new DispatcherTimer {Interval=TimeSpan.FromMilliseconds(16)};
        private string firmware = Path.Combine(AppDomain.CurrentDomain.BaseDirectory,"smartWatch.hex");
        private MemorySample shown;
        private long memoryStart, lastMemory, lastRequest;
        private bool memoryExpired;
        private TaskSnapshot shownTasks;
        private long tasksAt;
        private bool tasksExpired;
        private bool ListenOnly => Passive.IsChecked==true;

        void ModeChanged(object sender,RoutedEventArgs e)
        {
            if(Baud==null || port!=null) return;
            Baud.Visibility=ListenOnly ? Visibility.Visible : Visibility.Collapsed;
            if(ListenOnly) MemoryTab.IsChecked=true;
            MirrorTab.IsEnabled=!ListenOnly;
            Controls();
            Status("未连接",ListenOnly ? "只接收任务数据，请选择与固件一致的波特率。" : "手表模式支持镜像和系统资源。");
        }

        // Returns true once an extended snapshot has arrived for this session.
        bool UpdateTasks(long now)
        {
            var s=mirror.Tasks;
            if(s!=null && shownTasks!=s)
            {
                shownTasks=s;
                tasksAt=now;
                tasksExpired=false;
                if(ListenOnly) {
                    online=true;
                    Controls();
                    Status("监控中","被动接收任务列表，不向设备写入数据。");
                }
                CpuHint.Text=s.Cpu.State==1 ? $"CPU  {s.Cpu.Busy:0.0}%" : "";
                MemoryPanel.ShowTasks(s,now);
            }
            if(!tasksExpired && (shownTasks!=null || ListenOnly) && now-tasksAt>=4500)
            {
                tasksExpired=true;
                CpuHint.Text="";
                MemoryPanel.ClearTasks();
                MemoryPanel.ShowSample(null, "暂无任务帧，等待恢复");
                MemoryPanel.ShowCpu(null,now,"任务数据已过期");
                if(ListenOnly) {
                    online=false;
                    Status("等待数据","请核对波特率及固件的 0x85 上报。");
                }
            }
            return shownTasks!=null;
        }
        private CpuSample lastCpuSample;
        private long cpuAt, cpuRequest;
        private bool cpuExpired;
        private bool MemoryVisible => MemoryTab.IsChecked==true;
        private bool busy, held, changing, online;
        private int x,y, target=-1;
        private long lastData, lastPing, lastSync, lastTouch, lastLight, changedAt, syncStart;
        private string selected => Ports.SelectedItem as string;

        public MainWindow()
        {
            InitializeComponent();
            var area=SystemParameters.WorkArea;
            double scale = Math.Min(1, Math.Min((area.Width-20)/980, (area.Height-65)/705));
            Layout.LayoutTransform=new ScaleTransform(scale,scale);
            MinWidth=950*scale+18; MinHeight=700*scale+42;
            Width=Math.Min(Width,area.Width-10); Height=Math.Min(Height,area.Height-10);
            Screen.Source=bitmap;
            Ports.SelectionChanged += (_,e)=>Controls();
            Ports.DropDownOpened += (_,e)=>ScanPorts();
            if (!File.Exists(firmware))
                firmware=Path.Combine(AppDomain.CurrentDomain.BaseDirectory,"UI_Test.hex");
            if (!File.Exists(firmware))
                firmware=Path.Combine(AppDomain.CurrentDomain.BaseDirectory,"WatchLink_U575.hex");
            ScanPorts(); Choose(firmware);
            Status("未连接",selected==null?"请连接 USB 转串口后刷新列表":"首次使用请先烧录配套 HEX，再连接设备。");
            timer.Tick+=Tick;
            timer.Start();
            Closing+=ClosingWindow;
            Deactivated+=(_,e)=>Release();
        }

        void Status(string state, string message, bool error=false)
        {
            State.Text=state;
            Message.Text=message;
            Message.ToolTip=message;
            Dot.Fill=(Brush)new BrushConverter().ConvertFromString(error?"#D04D41":online?"#0C9B80":busy||port!=null?"#E49923":"#899AAF");
            Message.Foreground=error ? Brushes.Firebrick : (Brush)FindResource("Muted");
        }

        void SwitchView(object sender, RoutedEventArgs e)
        {
            if(MirrorPanel==null || MemoryPanel==null) return;
            Release();
            MirrorPanel.Visibility=MemoryVisible ? Visibility.Collapsed : Visibility.Visible;
            MemoryPanel.Visibility=MemoryVisible ? Visibility.Visible : Visibility.Collapsed;
            if(shownTasks==null) ResetMemory();
        }

        void ResetMemory()
        {
            shown=mirror.Memory; // Never display a cached sample from the previous view.
            memoryStart=time.ElapsedMilliseconds;
            lastRequest=-1500;
            lastMemory=0;
            memoryExpired=false;
            MemoryPanel.ShowSample(null, online ? "等待设备返回内存数据…" :
                busy ? "烧录期间暂停采集" : port!=null ? "屏幕同步完成后开始采集" : "未连接  ·  等待设备");
        }

        void UpdateMemory(long now)
        {
            if(!MemoryVisible || !online) return;
            if(mirror.Memory != null && shown!=mirror.Memory)
            {
                shown=mirror.Memory;
                lastMemory=now;
                memoryExpired=false;
                MemoryPanel.ShowSample(shown, "更新于  "+DateTime.Now.ToString("HH:mm:ss"));
            }
            else if (!memoryExpired && now-(lastMemory>0?lastMemory:memoryStart)>=4500)
            {
                memoryExpired=true;
                MemoryPanel.ShowSample(null, lastMemory>0 ? "数据已过期  ·  正在重试" :
                    "未收到数据  ·  请确认固件版本");
            }
        }

        void ResetCpu()
        {
            cpuAt=time.ElapsedMilliseconds;
            cpuRequest=-1500;
            lastCpuSample=null;
            cpuExpired=false;
            CpuHint.Text="";
            MemoryPanel.ShowCpu(null,cpuAt,online ? "等待首个采样窗口" :
                busy ? "烧录期间暂停采集" : port!=null ? "正在同步镜像" : "连接设备后开始采集");
        }

        void UpdateCpu(long now)
        {
            if(!online) return;
            var cpu=mirror.Cpu;
            if(cpu!=null && lastCpuSample!=cpu)
            {
                lastCpuSample=cpu;
                cpuAt=now;cpuExpired=false;
                CpuHint.Text=cpu.State==1 ? $"CPU  {cpu.Busy:0.0}%" : "";
                string detail=cpu.State==1 ? $"采样窗口  {cpu.Interval/1000000.0:0.00} s" :
                    cpu.State==0 ? "已建立基线，等待下一帧" : "计时异常，等待有效窗口";
                MemoryPanel.ShowCpu(cpu,now,detail);
            }
            else if(!cpuExpired && now-cpuAt>=4500)
            {
                cpuExpired=true;
                CpuHint.Text="";
                MemoryPanel.ShowCpu(null,now,lastCpuSample==null ?
                    "未收到 CPU 数据，请确认固件版本" : "CPU 数据已过期，正在重试");
            }
        }

        void Controls()
        {
            bool closed=port==null;
            Passive.IsEnabled=Baud.IsEnabled=closed && !busy;
            if (!online) {
                shownTasks=null; tasksExpired=false; tasksAt=time.ElapsedMilliseconds;
                MemoryPanel.ClearTasks();
                ResetMemory(); ResetCpu();
                if(ListenOnly) {
                    MemoryPanel.ShowSample(null,closed?"仅监控  ·  未连接":"等待通用任务帧");
                    MemoryPanel.ShowCpu(null,tasksAt,"仅接收串口数据");
                }
            }
            PortHint.Visibility=selected==null ? Visibility.Visible : Visibility.Collapsed;
            Ports.IsEnabled=Scan.IsEnabled=closed && !busy;
            Browse.IsEnabled=!busy;
            Connect.IsEnabled=!busy && (selected!=null || !closed);
            Connect.Content=closed?"连接设备":"断开连接";
            Burn.IsEnabled=!busy && selected!=null && File.Exists(firmware);
            Save.IsEnabled=Light.IsEnabled=online && !ListenOnly;
            Refresh.IsEnabled=!closed && !ListenOnly;
            Viewport.Visibility=online?Visibility.Visible:Visibility.Collapsed;
            Empty.Visibility=online?Visibility.Collapsed:Visibility.Visible;
            StepOne.Text=closed ? "1   按住 BOOT，按下并松开 RESET" : "1   点击下方按钮，先释放镜像串口";
            StepTwo.Text=closed ? "2   松开 BOOT，点击下方按钮" : "2   根据确认框提示进入 BOOT 模式";
            if(!online)
            {
                Coordinates.Text="320 × 240   ·   RGB565";
                Level.Text="—";
                changing=true; Light.Value=0; changing=false;
                LightInfo.Text="连接设备后可调节 LCD 背光";
            }
            SerialInfo.Text=ListenOnly?"8N1":busy?"USART1   ·   115200   ·   8E1":"USART1   ·   921600   ·   8N1";
        }

        void ScanPorts()
        {
            if(port!=null || busy) return;
            try
            {
                var old=selected;
                var names=SerialPort.GetPortNames().Distinct().OrderBy(s=>s.Length).ThenBy(s=>s).ToArray();
                Ports.ItemsSource=names;
                Ports.SelectedItem=names.Contains(old)?old:names.FirstOrDefault();
            }
            catch(Exception ex){Status("读取失败",ex.Message,true);}
            Controls();
        }
        void ScanClick(object sender, RoutedEventArgs e)
        {
            ScanPorts();
            Status("未连接",selected==null?"未发现串口，请检查 USB 数据线和 CH340 驱动。":"已刷新串口列表，请核对所选端口。");
        }

        void ConnectClick(object sender, RoutedEventArgs e)
        {
            if(port!=null) Disconnect("镜像已关闭，串口已释放。");
            else OpenMirror();
        }
        void OpenMirror()
        {
            if(busy || port!=null || selected==null)return;
            try
            {
                int rate=ListenOnly?int.Parse((string)((System.Windows.Controls.ComboBoxItem)Baud.SelectedItem).Content):921600;
                port=new SerialPort(selected,rate,Parity.None,8,StopBits.One) {
                    ReadTimeout=30,WriteTimeout=180,ReadBufferSize=131072,Handshake=Handshake.None
                };
                port.Open();
                port.DiscardInBuffer();
                lastData=lastPing=time.ElapsedMilliseconds;
                if(ListenOnly) {
                    mirror=new Mirror(true);
                    Controls();Status("等待数据","已打开串口，等待任务帧。");
                }
                else RequestSync();
            }
            catch(Exception ex) { Disconnect("无法连接 "+selected+"。"+ex.Message,true); }
        }

        bool Send(byte[] frame)
        {
            if (port==null || ListenOnly) return false;
            try {port.Write(frame,0,frame.Length);return true;}
            catch(Exception ex) {Disconnect("串口写入中断。"+ex.Message,true);return false;}
        }

        void RequestSync()
        {
            Release();
            if(!Send(Packet.Make(1))) return;
            mirror=new Mirror();
            syncStart=lastSync=time.ElapsedMilliseconds;
            target=-1;
            online=false;
            EmptyTitle.Text="正在同步屏幕";
            EmptyHint.Text="等待 STM32U575 返回首帧";
            Controls();
            Status("同步中","正在接收 LCD 画面…");
        }

        void Disconnect(string reason, bool error=false)
        {
            var old=port;
            port=null;
            held=online=false; target=-1;
            if(Screen.IsMouseCaptured) Screen.ReleaseMouseCapture();
            if(old!=null)
            {
                try {
                    if(old.IsOpen && !error && !ListenOnly) {
                        byte[] quit=Packet.Make(5);
                        old.Write(quit,0,quit.Length);
                    }
                } catch(Exception) { /* 已拔线时直接尝试关闭句柄 */ }
                try { old.Dispose(); }
                catch(Exception ex){reason="关闭串口失败。"+ex.Message; error=true;}
            }
            EmptyTitle.Text="等待设备连接";
            EmptyHint.Text="选择串口并连接，即可查看和操作 LCD 画面";
            Controls();Status("未连接",reason,error);
        }

        // 在 WPF 调度周期内批量取走串口缓冲，每轮最多更新一次位图，避免每个像素块都触发 UI 重绘。
        void Tick(object sender, EventArgs e)
        {
            if(port==null || busy) return;
            try
            {
                long now=time.ElapsedMilliseconds;
                if(!port.IsOpen) {Disconnect("串口已关闭。",true);return;}
                int before=mirror.ValidPackets;
                for(int i=0;i<8;i++) {
                    int available=port.BytesToRead;
                    if(available<=0) break;
                    int n=port.Read(rx,0,Math.Min(available,rx.Length));
                    mirror.Feed(rx,n);
                }
                if(ListenOnly) { UpdateTasks(now); return; }
                if(mirror.ValidPackets!=before) lastData=now;
                if(now-lastData>4000) {
                    Disconnect("没有收到镜像数据。请确认已烧录 WatchLink 固件，松开 BOOT 后按 RESET，并核对 J6。",true);
                    return;
                }
                if((mirror.Resync && now-lastSync>250) ||
                   (!mirror.Ready && (now-syncStart>3200 || (mirror.ValidPackets==0 && now-lastSync>900)))) {
                    RequestSync();return;
                }
                if(now-lastPing>=750)
                {
                    lastPing=now;
                    bool query=online && mirror.Ready && MemoryVisible && now-lastRequest>=1500;
                    bool cpu=online && mirror.Ready && now-cpuRequest>=1500;
                    bool modern=shownTasks!=null && !tasksExpired;
                    if(!Send(Packet.Heartbeat(query && !modern,cpu && !modern,cpu))) return;
                    if(query) lastRequest=now;
                    if(cpu) cpuRequest=now;
                }
                if(!mirror.Ready) {
                    if(online){Release();online=false;Controls();Status("同步中","数据包缺失，正在重新同步。");}
                    EmptyHint.Text=$"已接收 {mirror.Received} / 150 个图块";
                    return;
                }
                Paint();
                if(held && now-lastTouch>120) {lastTouch=now;if(!Send(Packet.Pointer(x,y,true)))return;}
                if(target>=0 && now-lastLight>=35) {
                    int level=target;target=-1;
                    lastLight=now;
                    if(!Send(Packet.Make(4,(byte)level)))return;
                }
                if(target<0 && !Light.IsMouseCaptureWithin && now-changedAt>240)
                    ShowLevel(mirror.Brightness);
                if(!UpdateTasks(now)) { UpdateCpu(now); UpdateMemory(now); }
            }
            catch(Exception ex){Disconnect("串口读取失败。"+ex.Message,true);}
        }

        void Paint()
        {
            if(mirror.Changed)
            {
                bitmap.WritePixels(new Int32Rect(0,0,320,240),mirror.Pixels,640,0);
                mirror.Changed=false;
            }
            if(online) return;
            online=true;Controls();ResetMemory();ResetCpu();
            ShowLevel(mirror.Brightness);
            Status("已连接","镜像已同步，可在「系统资源」查看 CPU 和内存。");
        }
        void ShowLevel(int p)
        {
            if(p<0 || (Light.Value==p && Level.Text==p+"%" && LightInfo.Text!="正在调节背光…")) return;
            changing=true;
            Light.Value=p;
            changing=false;
            Level.Text=p+"%";
            LightInfo.Text=p==0?"背光已关闭，向右拖动可恢复":"已同步到开发板   ·   PWM 2 kHz";
        }

        void LightChanged(object sender, RoutedPropertyChangedEventArgs<double> e)
        {
            if(!online || changing || port==null) return;
            target=(int)Math.Round(e.NewValue);
            changedAt=time.ElapsedMilliseconds;
            Level.Text=target+"%";
            LightInfo.Text="正在调节背光…";
        }

        void Locate(MouseEventArgs e)
        {
            var pt=e.GetPosition(Screen);
            x=Math.Max(0,Math.Min(319,(int)pt.X));
            y=Math.Max(0,Math.Min(239,(int)pt.Y));
            Coordinates.Text=$"X  {x}     Y  {y}";
        }
        void ScreenDown(object sender, MouseButtonEventArgs e)
        {
            if(!online) return;
            Locate(e); lastTouch=time.ElapsedMilliseconds;
            if(Screen.CaptureMouse()) { held=true; Send(Packet.Pointer(x,y,true)); }
        }
        void ScreenMove(object sender, MouseEventArgs e)
        {
            if(!online) return;
            Locate(e);
            if(held && e.LeftButton!=MouseButtonState.Pressed){Release();return;}
            long now=time.ElapsedMilliseconds;
            if(held && now-lastTouch>=16){lastTouch=now;Send(Packet.Pointer(x,y,true));}
        }
        void ScreenUp(object sender, MouseButtonEventArgs e) { Locate(e);Release(); }
        void ScreenLost(object sender, MouseEventArgs e) => Release();
        void ScreenLeave(object sender, MouseEventArgs e) { if(!held) Coordinates.Text="320 × 240   ·   RGB565"; }
        void Release()
        {
            if(!held) return;
            held=false;
            if(Screen.IsMouseCaptured)Screen.ReleaseMouseCapture();
            Send(Packet.Pointer(x,y,false));
        }
        void RefreshClick(object s,RoutedEventArgs e)=>RequestSync();
        void SaveClick(object s,RoutedEventArgs e)
        {
            var dialog=new SaveFileDialog{Filter="PNG 图像|*.png", FileName="LCD-"+DateTime.Now.ToString("yyyyMMdd-HHmmss")+".png"};
            if(dialog.ShowDialog(this)!=true)return;
            try{
                var encoder=new PngBitmapEncoder();
                encoder.Frames.Add(BitmapFrame.Create(new FormatConvertedBitmap(bitmap,PixelFormats.Bgr32,null,0)));
                using(var f=File.Create(dialog.FileName)) encoder.Save(f);
                Status(online?"已连接":"未连接","截图已保存到 "+dialog.FileName);
            }catch(Exception ex){Warning(ex.Message);}
        }

        void Choose(string path)
        {
            firmware=path;
            FileName.Text=File.Exists(path)?Path.GetFileName(path):"请选择 HEX 文件";
            FileName.ToolTip=path;
            FlashState(0,File.Exists(path)?"等待烧录":"请选择 HEX 文件");
            Controls();
        }
        void BrowseClick(object s,RoutedEventArgs e)
        {
            var select=new OpenFileDialog{Filter="Intel HEX 固件|*.hex",CheckFileExists=true};
            if(select.ShowDialog(this)==true)Choose(select.FileName);
        }
        void FlashState(int p,string description)
        {
            Progress.Value=p;Percent.Text=p+"%";ProgressText.Text=description;ProgressText.ToolTip=description;
        }
        void Warning(string message) => MessageBox.Show(this,message,"WatchLink",MessageBoxButton.OK,MessageBoxImage.Warning);

        async void BurnClick(object s,RoutedEventArgs e)
        {
            if(busy || selected==null) return;
            FirmwareImage image;
            try {image=FirmwareImage.Load(firmware);}
            catch(Exception ex){FlashState(0,"HEX 检查失败");Warning(ex.Message);return;}
            string name=selected;
            bool wasLive=port!=null;
            Disconnect("镜像串口已释放，请切换至系统烧录模式。");
            string info=$"设备   {name}  /  STM32U575RI\n文件   {firmware}\n\n"+
                $"将擦除并重写 HEX 覆盖的 {image.Pages.Count} 页（每页 8 KB）。\n这些页中的原程序和数据会被替换，空白处填充 FF。\n\n"+
                (wasLive?"镜像已断开。请按住 BOOT，按下并松开 RESET，再松开 BOOT。\n":"请确认已按住 BOOT，按下并松开 RESET，再松开 BOOT。\n")+"确认端口、文件和开发板型号正确，且已备份所需内容。\n\n现在开始烧录吗？";
            if(MessageBox.Show(this,info,"确认串口烧录",MessageBoxButton.YesNo,MessageBoxImage.Warning,MessageBoxResult.No)!=MessageBoxResult.Yes)
            {FlashState(0,"已取消"); Status("未连接","已取消，未写入芯片。");return;}
            busy=true; Controls();
            EmptyTitle.Text="正在烧录固件";EmptyHint.Text="请保持供电和串口连接，完成后再复位";
            Status("烧录中",name+" 正在连接系统 Bootloader，请勿断电。");
            bool ok=false;
            int percent=0;
            try
            {
                await Task.Run(() => {
                    using(var io=new BootPort(name))
                        new Programmer(io).Run(image,(p,t)=>Dispatcher.Invoke(()=>{
                            percent=p;FlashState(p,t);Status("烧录中",t+"，请勿断电。");
                        }));
                });
                ok=true;
            }
            catch(Exception ex){
                FlashState(percent,"烧录失败，请检查串口和 BOOT");
                Status("烧录失败",ex.Message,true);Warning(ex.Message+"\n\n如果已经开始写入，请重新进入 BOOT 模式并完整烧录。");
            }
            finally {
                busy=false;Controls();EmptyTitle.Text="等待设备连接";EmptyHint.Text="选择串口并连接，即可查看和操作 LCD 画面";
            }
            if(!ok)return;
            Status("未连接","回读校验通过。请松开 BOOT，按 RESET 启动程序。");
            if(MessageBox.Show(this,"写入成功，所有目标页回读一致。\n\n松开 BOOT，按一次 RESET 运行程序。\n如果烧录的是 WatchLink 固件，现在连接镜像吗？","烧录完成",
                  MessageBoxButton.YesNo,MessageBoxImage.Information)==MessageBoxResult.Yes) OpenMirror();
        }
        void ClosingWindow(object sender,CancelEventArgs e)
        {
            if(busy){e.Cancel=true;Warning("烧录和校验期间请保持窗口打开。");return;}
            timer.Stop();Disconnect("已关闭");
        }
        void HelpClick(object s,RoutedEventArgs e)
        {
            MessageBox.Show(this,
                "① 连接核心板 USB 转串口，J6 短接 3–5、2–4（CH340E）。\n    使用板载 Link 串口时改接 1–3、4–6。关闭其他串口软件。\n\n"+
                "② 选择 COM 口和配套 HEX，点击「开始烧录」。按提示进入 BOOT 模式后确认。成功后松开 BOOT，按 RESET。\n\n"+
                "③ 点击「连接设备」开始镜像。可在画面上单击、按住拖动，或用右侧滑块调节背光。调至 0% 后仍可从电脑恢复。\n\n"+
                "④「系统资源」显示实时任务列表、最近 60 秒的 CPU 负载及内存。用配套 smartWatch.hex 查看当前栈和历史峰值，切回镜像仍记录 CPU。\n\n"+
                "⑤ 无屏幕项目请勾选「仅监控」并选择波特率。固件需主动发送通用任务帧。\n\n"+
                "烧录仅适用于配套固件及 STM32U575RI 默认非安全启动配置。\n镜像 921600 8N1    ·    系统串口烧录 115200 8E1",
                "WatchLink 1.3.1   ·   接线与使用", MessageBoxButton.OK, MessageBoxImage.Information);
        }
    }
}
