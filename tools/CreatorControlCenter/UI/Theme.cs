using System.Windows;
using System.Windows.Media;
namespace Oasis.Control.UI;
public static class Theme {
 public static readonly string[] Names=["Cyan Cloud","Cyber Magenta","Phosphor / Army Green","Black Tone"];
 private static readonly string[][] Colors=[
  ["#14252D","#223A43","#8DD9DF","#DFEEF0","#A9C2C7"],
  ["#211623","#352537","#D990CC","#EADDE9","#C5A8C1"],
  ["#171E15","#283525","#A4D18A","#E0E8D9","#B2C3A7"],
  ["#101113","#202226","#A6A9B1","#DFE1E5","#A5A8AF"]];
 public static void Apply(string name){
  var i=Array.IndexOf(Names,name);if(i<0)i=0;
  var keys=new[]{"Bg","Panel","Accent","Fg","Muted"};
  for(int j=0;j<keys.Length;j++){var b=new SolidColorBrush((Color)ColorConverter.ConvertFromString(Colors[i][j])!);b.Freeze();Application.Current.Resources[keys[j]]=b;}
 }
}