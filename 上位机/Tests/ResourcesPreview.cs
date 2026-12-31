using System;
using System.IO;
using System.Reflection;
using System.Windows;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Controls;
using WatchLink;

class ResourcesPreview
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
            Func<string> stack0=()=> (string)rows.Items[0].GetType().GetProperty("Free").GetValue(rows.Items[0]);
            check(((TextBlock)window.FindName("FileName")).Text=="UI_Test.hex","firmware name");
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
            Save(window,"Resources",1096,745);
            Save(window,"Compact",950,700);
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
            Console.WriteLine("WPF: tabs / offline / legacy 1.0 and 1.1 / baseline / 60s history / stale / recovery / disconnect OK");
            window.Close();app.Shutdown();return 0;
        }
        catch(Exception ex){Console.WriteLine(ex);return 1;}
    }
}
