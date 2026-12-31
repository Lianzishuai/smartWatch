using System;
using System.Collections.Generic;
using System.Windows;
using System.Windows.Media;

namespace WatchLink
{
    // Only validated measurements are drawn. Use receive timestamps so
    // an occasional missed poll does not compress the 60-second timeline.
    public sealed class LoadChart : FrameworkElement
    {
        readonly List<Point> history=new List<Point>(44);
        static readonly Pen grid=new Pen(new SolidColorBrush(Color.FromRgb(220,231,234)),1);
        static readonly Brush line=new SolidColorBrush(Color.FromRgb(6,144,129));
        static readonly Pen curve=new Pen(line,2);
        static readonly Brush fill=new LinearGradientBrush(Color.FromArgb(88,12,173,146),
                                                            Color.FromArgb(12,12,173,146),90);
        internal int Count => history.Count;
        internal double Update(long now,double? value)
        {
            if(!value.HasValue || (history.Count>0 && now-history[history.Count-1].X>=4500))
                history.Clear();
            if(value.HasValue)
            {
                history.Add(new Point(now,value.Value));
                while(history.Count>0 && (now-history[0].X>60000 || history.Count>80))
                    history.RemoveAt(0);
            }
            double peak=0;
            foreach(var p in history) peak=Math.Max(peak,p.Y);
            InvalidateVisual();
            return peak;
        }
        protected override void OnRender(DrawingContext dc)
        {
            var w=ActualWidth; var h=ActualHeight;
            if(w<=0 || h<=0) return;
            for(int i=0;i<=4;i++)
            {
                double x=w*i/4;
                dc.DrawLine(grid,new Point(x,0),new Point(x,h));
                if(i%2==0) dc.DrawLine(grid,new Point(0,h*i/4),new Point(w,h*i/4));
            }
            if(history.Count==0) return;
            double end=history[history.Count-1].X;
            Point Plot(Point p) => new Point(w*(1-(end-p.X)/60000),h*(1-p.Y/100));
            int start=0;
            for(int i=1;i<=history.Count;i++)
            {
                if(i<history.Count && history[i].X-history[i-1].X<2500) continue;
                var shape=new StreamGeometry();
                var first=Plot(history[start]);var last=Plot(history[i-1]);
                using(var g=shape.Open())
                {
                    g.BeginFigure(new Point(first.X,h),true,false);
                    g.LineTo(first,false,false);
                    for(int k=start+1;k<i;k++) g.LineTo(Plot(history[k]),true,true);
                    g.LineTo(new Point(last.X,h),false,false);
                }
                shape.Freeze();
                dc.DrawGeometry(fill,curve,shape);
                dc.DrawEllipse(line,null,last,3,3);
                start=i;
            }
        }
    }
}
