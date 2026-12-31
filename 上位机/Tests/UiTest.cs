using System;
using System.IO;
using System.Reflection;
using System.Windows;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Controls;
using WatchLink;

class UiTest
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
            Save(window,"idle",1096,745);
            const BindingFlags flags=BindingFlags.Instance|BindingFlags.NonPublic;
            var mirror=typeof(MainWindow).GetField("mirror",flags).GetValue(window);
            var combo=(ComboBox)window.FindName("Ports");
            combo.ItemsSource=new string[]{"COM3"};combo.SelectedIndex=0;
            foreach(string file in new[]{"first","click"})
            {
                var data=File.ReadAllBytes(file+".bin");
                mirror.GetType().GetMethod("Feed",flags).Invoke(mirror,new object[]{data,data.Length});
                typeof(MainWindow).GetMethod("Paint",flags).Invoke(window,null);
                ((Button)window.FindName("Connect")).Content="断开连接";
                ((Button)window.FindName("Refresh")).IsEnabled=true;
                combo.IsEnabled=false;((Button)window.FindName("Scan")).IsEnabled=false;
                ((TextBlock)window.FindName("StepOne")).Text="1   点击下方按钮，先释放镜像串口";
                ((TextBlock)window.FindName("StepTwo")).Text="2   根据确认框提示进入 BOOT 模式";
                if(file=="first") Save(window,"connected",1096,745);
                else Save(window,"small",950,700);
            }
            window.Close();app.Shutdown();return 0;
        }
        catch(Exception ex) { Console.WriteLine(ex);return 1; }
    }
}

