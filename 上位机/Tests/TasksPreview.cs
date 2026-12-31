using System;
using System.IO;
using System.Reflection;
using System.Windows;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Controls;
using WatchLink;

class TasksPreview
{
    static void Save(MainWindow window, string name, int w, int h)
    {
        var layout=(Grid)window.FindName("Layout");
        layout.LayoutTransform=Transform.Identity;
        layout.Background=window.Background;
        layout.Measure(new Size(w,h));layout.Arrange(new Rect(0,0,w,h));layout.UpdateLayout();
        var bmp=new RenderTargetBitmap(w,h,96,96,PixelFormats.Pbgra32);
        bmp.Render(layout);
        var png=new PngBitmapEncoder();
        png.Frames.Add(BitmapFrame.Create(bmp));
        using(var file=File.Create(name+".png")) png.Save(file);
        Console.WriteLine(name+" "+w+" x "+h);
    }

    [STAThread]
    static int Main()
    {
        try
        {
            
            var app=new Application();
            var window=new MainWindow();
            const BindingFlags flags=BindingFlags.Instance|BindingFlags.NonPublic;
            Action<bool,string> check=(ok,msg)=>{if(!ok) throw new Exception(msg);};
            Action<string,object[]> call=(method,args)=>typeof(MainWindow).GetMethod(method,flags).Invoke(window,args);
            var mirror=typeof(MainWindow).GetField("mirror",flags).GetValue(window);
            Action<string> feed=file=>{
                var data=File.ReadAllBytes(file+".bin");
                mirror.GetType().GetMethod("Feed",flags).Invoke(mirror,new object[]{data,data.Length});
            };
            var memory=(RadioButton)window.FindName("MemoryTab");
            var screen=(RadioButton)window.FindName("MirrorTab");
            var panel=(FrameworkElement)window.FindName("MemoryPanel");
            var label=(TextBlock)panel.FindName("Reading");
            var rows=(ItemsControl)panel.FindName("Stacks");
            var poolRows=(ItemsControl)panel.FindName("Pools");
            var formatter=poolRows.Items[0].GetType().GetMethod("Words",BindingFlags.NonPublic|BindingFlags.Static);
            Func<uint,string> words=b=>(string)formatter.Invoke(null,new object[]{b});
            check(words(65536)==16384.ToString("#,0.##")+" 字" && words(98304)==24576.ToString("#,0.##")+" 字" &&
                  words(5)==1.25m.ToString("#,0.##")+" 字" && words(0)=="0 字","word units");
            Func<string> stack0=()=>rows.Items.Count==0?"—":(string)rows.Items[0].GetType().GetProperty("Free").GetValue(rows.Items[0]);
            check(((TextBlock)window.FindName("FileName")).Text=="smartWatch.hex","firmware name");
            var combo=(ComboBox)window.FindName("Ports");
            combo.ItemsSource=new string[]{"模拟端口"}; combo.SelectedIndex=0;
            memory.IsChecked=true;
            check(label.Text.Contains("未连接") && stack0()=="—","offline");
            Save(window,"Offline",950,700);
            screen.IsChecked=true;
            feed("first");
            call("Paint",null);
            ((Button)window.FindName("Connect")).Content="断开连接";
            ((Button)window.FindName("Refresh")).IsEnabled=true;
            combo.IsEnabled=false; ((Button)window.FindName("Scan")).IsEnabled=false;
            ((TextBlock)window.FindName("StepOne")).Text="1   点击下方按钮，先释放镜像串口";
            ((TextBlock)window.FindName("StepTwo")).Text="2   根据确认框提示进入 BOOT 模式";
            var state=(TextBlock)window.FindName("State");
            var message=(TextBlock)window.FindName("Message");
            state.Text="模拟预览";
            message.Text="电脑端 LVGL 渲染，CPU 数值为模拟数据。未连接开发板。";
            var cpu=(TextBlock)panel.FindName("CpuValue");
            var detail=(TextBlock)panel.FindName("CpuStatus");
            var graph=panel.FindName("History");
            Func<int> count=()=> (int)graph.GetType().GetProperty("Count",flags).GetValue(graph);
            memory.IsChecked=true;
            call("UpdateMemory",new object[]{100000L});
            call("UpdateCpu",new object[]{100000L});
            check(label.Text.Contains("未收到") && cpu.Text=="—" && detail.Text.Contains("未收到") && stack0()=="—","1.0 fallback");
            feed("memory");
            call("UpdateMemory",new object[]{101000L});
            check(label.Text.Contains("更新于") && stack0()==8352.ToString("N0") && cpu.Text=="—","1.1 memory, no CPU");
            screen.IsChecked=true;
            var wire=File.ReadAllBytes("cpu.bin");
            Action<int,long> next=(i,t)=>{
                byte[] frame=new byte[29]; Array.Copy(wire,i*29,frame,0,29);
                mirror.GetType().GetMethod("Feed",flags).Invoke(mirror,new object[]{frame,frame.Length});
                call("UpdateCpu",new object[]{t});
            };
            next(0,102000L);
            check(detail.Text.Contains("基线") && cpu.Text=="—" && count()==0,"baseline");
            for(int i=1;i<=44;i++) next(i,102000L+1500*i);
            check(count()==41 && cpu.Text==38.0.ToString("0.0")+"%","60s sliding window while mirroring");
            Save(window,"Mirror",1096,745);
            memory.IsChecked=true;
            check(stack0()=="—" && count()==41,"keep CPU history across tabs");
            feed("memory");call("UpdateMemory",new object[]{168000L});
            label.Text="模拟数据  ·  非实板读数";
            message.Text="CPU 和 FreeRTOS 内存为模拟数据，LVGL 来自电脑端渲染。未连接开发板。";
            Save(window,"Legacy",1096,745);

            call("UpdateMemory",new object[]{172501L});
            call("UpdateCpu",new object[]{172501L});
            check(label.Text.Contains("过期") && stack0()=="—" && cpu.Text=="—" && count()==0,"expiry");
            feed("memory");call("UpdateMemory",new object[]{173000L});
            next(1,173000L);
            check(label.Text.Contains("更新于") && count()==1,"recovery");
            screen.IsChecked=true;
            check(panel.Visibility==Visibility.Collapsed && ((Grid)window.FindName("MirrorPanel")).Visibility==Visibility.Visible,"mirror return");
            memory.IsChecked=true;
            call("Disconnect",new object[]{"测试断开",false});
            check(label.Text.Contains("未连接") && stack0()=="—" && count()==0 && cpu.Text=="—","disconnect");
            var toggle=(CheckBox)window.FindName("Passive");
            toggle.IsChecked=true;
            check(!screen.IsEnabled && memory.IsChecked==true,"monitor mode");
            var mon=Activator.CreateInstance(mirror.GetType(),flags,null,new object[]{true},null);
            typeof(MainWindow).GetField("mirror",flags).SetValue(window,mon);
            var template=File.ReadAllBytes("timeline.task");
            Action<byte[],long> taskFrame=(bytes,t)=>{
                mon.GetType().GetMethod("Feed",flags).Invoke(mon,new object[]{bytes,bytes.Length});
                call("UpdateTasks",new object[]{t});
            };
            taskFrame(File.ReadAllBytes("start.task"),175000);
            check(rows.Items.Count==8 && count()==0,"dynamic baseline");
            for(int i=0;i<44;i++){
                var bytes=new byte[367];Array.Copy(template,i*367,bytes,0,367);
                taskFrame(bytes,176500+1500*i);
            }
            Func<int,string,string> field=(i,prop)=>(string)rows.Items[i].GetType().GetProperty(prop).GetValue(rows.Items[i]);
            check(count()==41 && field(7,"Name")=="采集" && field(7,"Capacity")=="—" && field(7,"Free")=="164","unknown capacity");
            check(field(1,"State")=="运行" && field(6,"State")=="挂起" && field(2,"State")=="就绪" && field(4,"State")=="阻塞","task states");
            check(field(0,"CurrentStack")=="—","legacy frame lacks stack sample");
            taskFrame(File.ReadAllBytes("monitorBase.task"),241100);
            check(rows.Items.Count==9 && field(8,"Name")=="taskHeartbeat" && field(8,"CurrentStack")=="160","heartbeat task");
            var warning=(TextBlock)panel.FindName("WarningText");
            var fault=(TextBlock)panel.FindName("FaultText");
            check(warning.Text.Contains("严重预警") && warning.Text.Contains("taskEnvironment"),"stack warning");
            check(fault.Text.Contains("任务栈溢出") && fault.Text.Contains("taskHealth"),"saved fault");
            string peak=field(0,"Used");
            check(field(0,"CurrentStack")=="512","initial SP");
            taskFrame(File.ReadAllBytes("monitorLive.task"),241200);
            check(field(0,"CurrentStack")=="768" && field(0,"Used")==peak && field(7,"CurrentStack")=="—","stack moved, peak retained");
            label.Text="模拟数据  ·  非实板读数";
            state.Text="模拟预览";
            message.Text="任务名称、状态和读数为模拟数据，未连接开发板。";
            ((Button)window.FindName("Connect")).Content="断开连接";
            combo.IsEnabled=false; toggle.IsEnabled=false;
            ((Button)window.FindName("Scan")).IsEnabled=false;
            ((ComboBox)window.FindName("Baud")).IsEnabled=false;
            Save(window,"Tasks",1096,745);
            Save(window,"Compact",950,700);
            var sort=(ComboBox)panel.FindName("SortPicker");
            sort.SelectedIndex=4;check(field(0,"CurrentStack")=="768","current stack order");
            sort.SelectedIndex=1;check(field(0,"Name")=="IDLE","CPU order");
            sort.SelectedIndex=2;check(field(0,"Name")=="taskLVGL","priority order");
            sort.SelectedIndex=3;check(field(0,"Free")=="112","low watermark order");
            sort.SelectedIndex=0;
            var scroll=(ScrollViewer)panel.FindName("TaskScroll");
            scroll.ScrollToEnd();Save(window,"Scrolled",950,700);
            taskFrame(File.ReadAllBytes("reuse.task"),242500);
            check(fault.Text.Contains("未上报"),"old firmware clears fault display");
            check(field(7,"Number")=="55" && field(7,"Name")=="Replacement","reused handle");
            taskFrame(File.ReadAllBytes("removed.task"),244000);
            check(rows.Items.Count==7,"deleted");
            taskFrame(File.ReadAllBytes("full.task"),245500);check(rows.Items.Count==24,"full");
            taskFrame(File.ReadAllBytes("overflow.task"),247000);
            check(rows.Items.Count==0 && ((TextBlock)panel.FindName("CountText")).Text.Contains("超过"),"overflow");
            taskFrame(File.ReadAllBytes("back.task"),248500);check(rows.Items.Count==4,"recovery");
            taskFrame(File.ReadAllBytes("guard200.task"),248510);
            check(warning.Text.Contains("余量预警") && warning.Text.Contains("FreeRTOS") && warning.Text.Contains("LVGL"),"20% warning");
            taskFrame(File.ReadAllBytes("guard100.task"),248520);
            check(warning.Text.Contains("严重预警") && fault.Text.Contains("taskClock"),"10% critical and watchdog");
            taskFrame(File.ReadAllBytes("guard201.task"),248530);
            check(warning.Text.Contains("未触发预警") && fault.Text.Contains("暂无故障"),"warning recovery");
            Console.WriteLine("Guard: pool thresholds, recovery, stale, stack fault and watchdog report OK");
            call("UpdateTasks",new object[]{253100L});
            check(rows.Items.Count==0 && cpu.Text=="—" && fault.Text.Contains("未上报") && warning.Text.Contains("等待"),"passive expired");
            call("Disconnect",new object[]{"结束测试",false});
            Console.WriteLine("Dynamic: passive mode / 8 rows / UTF-8 / states / sorting / reuse / deletion / capacity / expiry OK");
            Console.WriteLine("WPF: tabs / offline / legacy 1.0 and 1.1 / baseline / 60s history / stale / recovery / disconnect OK");
            window.Close();app.Shutdown();return 0;
        }
        catch(Exception ex){Console.WriteLine(ex);return 1;}
    }
}
