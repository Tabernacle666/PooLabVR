using System.Windows;
using System.Windows.Media;
using Oasis.Control.Telemetry;
namespace Oasis.Control.UI;
public sealed class MetricChart:FrameworkElement {
 private readonly Dictionary<string,Queue<double?>> history=new();
 private Metric[] latest=[];
 private int capacity=60;
 public MetricChart(){MinHeight=110;Loaded+=(_,_)=>InvalidateVisual();}
 public void SetRange(int samples){capacity=samples;InvalidateVisual();}
 public void Add(Metric[] metrics){latest=metrics;foreach(var m in metrics){if(!history.TryGetValue(m.Name,out var q))history[m.Name]=q=new();q.Enqueue(m.Percent);while(q.Count>3600)q.Dequeue();}InvalidateVisual();}
 protected override void OnRender(DrawingContext dc){
  base.OnRender(dc);var fg=(Brush)FindResource("Fg");var muted=(Brush)FindResource("Muted");var accent=(Brush)FindResource("Accent");
  if(latest.Length==0){Draw("Mesures en attente",fg,0,0,13,dc);return;}
  double row=ActualHeight/latest.Length;
  for(int i=0;i<latest.Length;i++){
   var m=latest[i];var y=i*row;var value=m.Percent.HasValue?$"{m.Percent:0}%":"—";
   Draw(m.Name+"  "+value,accent,0,y,Math.Min(14,row*.43),dc);
   var x=Math.Max(82,ActualWidth*.34);var w=Math.Max(0,ActualWidth-x-3);var h=Math.Max(8,row-18);
   var values=history[m.Name].TakeLast(capacity).ToArray();Point? prev=null;var pen=new Pen(accent,1.2);
   for(int j=0;j<values.Length;j++){if(values[j] is not double n){prev=null;continue;}var next=new Point(x+w*(j+capacity-values.Length)/Math.Max(1,capacity-1),y+h*(1-Math.Clamp(n,0,100)/100));if(prev is Point a)dc.DrawLine(pen,a,next);prev=next;}
   Draw(m.Detail,muted,0,y+row*.47,Math.Min(11,row*.34),dc);
  }
 }
 private void Draw(string text,Brush brush,double x,double y,double size,DrawingContext dc){if(size<5)return;var f=new FormattedText(text,System.Globalization.CultureInfo.CurrentCulture,FlowDirection.LeftToRight,new Typeface("Segoe UI"),size,brush,VisualTreeHelper.GetDpi(this).PixelsPerDip){MaxTextWidth=Math.Max(1,ActualWidth-x),MaxLineCount=1,Trimming=TextTrimming.CharacterEllipsis};dc.DrawText(f,new Point(x,y));}
}