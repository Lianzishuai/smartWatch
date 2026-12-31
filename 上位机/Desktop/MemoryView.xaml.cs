using System;
using System.Linq;
using System.Windows.Controls;
using System.Windows.Media;

namespace WatchLink
{
    public partial class MemoryView : UserControl
    {
        public MemoryView() { InitializeComponent(); }

        sealed class Row
        {
            static readonly string[] names={"FreeRTOS 堆","LVGL 独立池","taskLVGL","taskWatchLink","Idle","Timer"};
            static readonly string[] sources={"","","动态","动态","空闲 · 静态","定时器 · 静态"};
            public string Name {get;}
            public string Source {get;}
            public string Ink {get;}
            public string Label {get;}="—";
            public string Summary {get;}="已占 / 总量  —";
            public string Detail {get;}
            public string Capacity {get;}="—";
            public string Free {get;}="—";
            public string Used {get;}="—";
            public string Details {get;}="暂无数据";
            public double Percent {get;}
            // STM32U575 每字 4 字节。保留不足一字的部分，避免显示时丢失余量。
            static string Words(uint bytes) => (bytes/4m).ToString("#,0.##")+" 字";

            public double CpuPercent {get;}
            public string CpuLabel {get;}="—";
            public string CpuInk {get;}
            public string Number {get;}="—";
            public string State {get;}="—";
            public string StateInk {get;}="#556C82";
            public string StateBackground {get;}="#ECF1F6";
            public string Priority {get;}="—";
            public int PriorityValue {get;}
            public double LivePercent {get;}
            public uint? CurrentBytes {get;}
            public string CurrentStack {get;}="—";
            public string CurrentRatio {get;}="";
            public uint MarginBytes {get;}=uint.MaxValue;

            internal Row(TaskSnapshot.Entry task,CpuSample cpu)
               :this(2,task.Size==0?null:new MemorySample.Meter {Capacity=task.Size,Free=task.Low})
            {
                Number=task.Id.ToString();
                Name=task.Name;
                Source=new[]{"来源未知","动态栈","静态栈"}[task.Kind];
                PriorityValue=task.Priority;
                Priority=task.Priority.ToString();
                State=new[]{"运行","就绪","阻塞","挂起","删除","未知"}[task.State];
                if(task.State==0){StateInk="#006957";StateBackground="#D8F6EA";}
                if(task.State==1){StateInk="#255FA1";StateBackground="#E2EFFF";}
                if(task.State==3){StateInk="#92590E";StateBackground="#FFF1D6";}
                CpuInk=task.Idle?"#637A93":"#356FC4";
                if(cpu.State==1) {
                    CpuPercent=100.0*task.Elapsed/cpu.Interval;
                    CpuLabel=CpuPercent>0 && CpuPercent<0.05 ? "<0.1%" : CpuPercent.ToString("0.0")+"%";
                }
                CurrentBytes=task.CurrentBytes;
                if(CurrentBytes.HasValue && task.Size>0) {
                    CurrentStack=CurrentBytes.Value.ToString("N0");
                    LivePercent=100.0*CurrentBytes.Value/task.Size;
                    CurrentRatio=LivePercent.ToString("0.#")+"%";
                }
                MarginBytes=task.Low;
                Free=task.Low.ToString("N0");
                Details=$"#{Number}  {Name}  ·  {Source}  ·  {State}  ·  优先级 {Priority}\n"+
                    (task.Size>0 ? Details : $"历史最小余量 {Free} B，未上报栈容量");
                Details+=CurrentBytes.HasValue
                    ? $"\n当前栈 {CurrentStack} B（{CurrentRatio}），余量 {task.Size-CurrentBytes.Value:N0} B"
                    : "\n未收到当前栈指针采样，请确认固件支持。";
            }

            internal Row(int i, MemorySample.Meter m,CpuSample cpu=null)
            {
                Name=names[i];
                Source=sources[i];
                CpuInk=i==4 ? "#637A93" : "#356FC4";
                if(i>=2 && cpu!=null)
                {
                    CpuPercent=cpu.Percent[i-2];
                    CpuLabel=CpuPercent>0 && CpuPercent<0.05 ? "<0.1%" : CpuPercent.ToString("0.0")+"%";
                }
                string extra = i==0 ? "历史最低可用  " : "最大空闲块  ";
                Detail=extra+"—";
                Ink=i==1 ? "#3976C6" : "#058678";
                if(m==null) return;
                Percent=100.0*m.Used/m.Capacity;
                Label=Percent.ToString("0.#")+"%";
                Capacity=m.Capacity.ToString("N0");
                Used=m.Used.ToString("N0");
                MarginBytes=m.Free;
                Free=m.Free.ToString("N0");
                if(i<2)
                {
                    if(Percent>=90) Ink="#C84D38"; else if(Percent>=80) Ink="#B87612";
                    Summary="已占 "+Words(m.Used)+"  /  "+Words(m.Capacity);
                    Detail=extra+Words(m.Extra);
                    Details=$"1 字 = 4 字节\n总量 {Words(m.Capacity)}，已占 {Words(m.Used)}，可用 {Words(m.Free)}，{extra}{Words(m.Extra)}";
                    Free=Words(m.Free);
                }
                else
                {
                    if(Percent>=90 || m.Free<=64) Ink="#C84D38";
                    else if(Percent>=80 || m.Free<=128) Ink="#B87612";
                    Details=$"分配 {Capacity} B − 历史最小余量 {Free} B = 估算峰值 {Used} B";
                }
            }
        }

        private MemorySample memory;
        private CpuSample current;
        TaskSnapshot tasks;

        internal void ClearTasks()
        {
            tasks=null; memory=null; current=null;
            RefreshTasks();
        }

        internal void ShowTasks(TaskSnapshot frame,long now)
        {
            tasks=frame;
            var cpu=frame.Cpu;
            ShowCpu(cpu,now,cpu.State==1?$"采样窗口  {cpu.Interval/1000000.0:0.00} s":
                frame.Overflow?"任务数量超限":cpu.State==0?"已建立基线，等待下一帧":"计时不可用，保留任务信息");
            ShowSample(frame.Pools,"更新于  "+DateTime.Now.ToString("HH:mm:ss"));
        }

        void SortChanged(object sender,SelectionChangedEventArgs e)
        {
            if(Stacks!=null) { TaskScroll.ScrollToTop(); RefreshTasks(); }
        }

        private void ShowProtection(Row[] rows)
        {
            var warnings=new System.Collections.Generic.List<string>();
            bool critical=false;
            for(int i=0;i<2;i++) {
                var m=memory?.Rows[i];
                if(m==null || m.Capacity==0) continue;
                double pct=100.0*m.Free/m.Capacity;
                if(pct<=20) {
                    critical|=pct<=10;
                    warnings.Add((i==0?"FreeRTOS 堆":"LVGL 池")+$"剩余 {pct:0.#}%");
                }
            }
            foreach(var r in rows) {
                if(r.MarginBytes==uint.MaxValue) continue;
                double used=Math.Max(r.Percent,r.LivePercent);
                if(used>=80 || r.MarginBytes<=128) {
                    critical|=used>=90 || r.MarginBytes<=64;
                    warnings.Add(r.Name+" 栈"+(r.LivePercent>r.Percent ? $"当前 {r.LivePercent:0.#}%" : $"最少余 {r.Free} B"));
                }
            }
            bool alert=warnings.Count!=0;
            WarningText.Text=alert ? (critical?"严重预警  ":"余量预警  ")+string.Join("  ·  ",warnings) :
                (memory?.Rows[0]==null && memory?.Rows[1]==null && rows.Length==0 ? "等待内存数据" :
                  "已上报数据未触发预警  ·  堆剩余 ≤20% 或栈占用 ≥80%、最小余量 ≤128 B 时提醒");
            WarningText.ToolTip=WarningText.Text.Replace("  ·  ","\n");
            WarningText.Foreground=critical?Brushes.Firebrick:alert?Brushes.DarkGoldenrod:Brushes.Teal;
            SafetyPanel.Background=critical?Brushes.MistyRose:alert?Brushes.Cornsilk:Brushes.AliceBlue;
            FaultText.Text=tasks?.Protection ?? "看门狗状态未上报";
            FaultText.ToolTip=FaultText.Text;
        }

        private void RefreshTasks()
        {
            bool legacy=tasks==null && (memory!=null || current!=null);
            Row[] rows=tasks!=null ? tasks.Rows.OrderBy(t=>t.Id).Select(t=>new Row(t,tasks.Cpu)).ToArray() :
                legacy ? new[]{2,3,5,4}.Select(i=>new Row(i,memory?.Rows[i],current)).ToArray() : new Row[0];
            CountText.Text=tasks?.Overflow==true ? $"超过 {tasks.Limit} 项上限" :
                legacy ? "旧版固定列表" : tasks==null?"等待数据":$"{rows.Length} 个任务";
            TableNote.Text=legacy ? "旧固件未上报状态和优先级" :
                tasks?.Overflow==true ? $"共 {tasks.Total} 个任务，未显示部分统计" :
                tasks!=null && tasks.Cpu.State==1 && tasks.Retired>0 ?
                    $"含本窗口已删除任务 CPU  {100.0*tasks.Retired/tasks.Cpu.Interval:0.0}%" :
                tasks!=null && !rows.Any(t=>t.CurrentBytes.HasValue) ? "当前栈未上报，请更新固件" :
                    "当前栈取自采样时刻，峰值按历史余量估算";
            TableEmpty.Text=tasks?.Overflow==true?"任务表超出容量，本次未返回列表":"等待任务列表";
            TableEmpty.Visibility=rows.Length==0 ? System.Windows.Visibility.Visible : System.Windows.Visibility.Collapsed;
            if(SortPicker.SelectedIndex==1) rows=rows.OrderByDescending(t=>t.CpuPercent).ToArray();
            if(SortPicker.SelectedIndex==2) rows=rows.OrderByDescending(t=>t.PriorityValue).ToArray();
            if(SortPicker.SelectedIndex==3) rows=rows.OrderBy(t=>t.MarginBytes).ToArray();
            if(SortPicker.SelectedIndex==4) rows=rows.OrderByDescending(t=>t.CurrentBytes).ToArray();
            ShowProtection(rows);
            Stacks.ItemsSource=rows;
        }

        internal void ShowCpu(CpuSample cpu,long now,string detail)
        {
            current=cpu!=null && cpu.State==1 ? cpu : null;
            CpuStatus.Text=detail;
            CpuTotal.Value=current?.Busy ?? 0;
            CpuValue.Text=current==null ? "—" : current.Busy.ToString("0.0")+"%";
            double max=History.Update(now,current?.Busy);
            Peak.Text=current==null ? "" : $"60 秒峰值  {max:0.0}%";
            if(tasks==null) RefreshTasks();
        }

        internal void ShowSample(MemorySample sample, string status)
        {
            Reading.Text=status;
            Reading.Foreground=sample==null ? Brushes.SlateGray : Brushes.Teal;
            Badge.Background=sample==null ? new SolidColorBrush(Color.FromRgb(239,244,248)) :
                                             new SolidColorBrush(Color.FromRgb(225,246,240));
            memory=sample;
            Pools.ItemsSource=Enumerable.Range(0,2).Select(i=>new Row(i,sample?.Rows[i])).ToArray();
            RefreshTasks();
        }
    }
}
