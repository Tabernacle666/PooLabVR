using System.Windows;
namespace Oasis.Control;
public partial class App : Application {
 protected override void OnStartup(StartupEventArgs e) {
  base.OnStartup(e);
  var window = new UI.Cockpit(); MainWindow = window; window.Show();
 }
}