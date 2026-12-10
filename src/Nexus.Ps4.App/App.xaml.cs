using System.IO;
using System.Windows;
using Nexus.Ps4.Catalog;
using Nexus.Ps4.Catalog.ViewModels;
using Nexus.Ps4.CusaDb;

namespace Nexus.Ps4.App;

public partial class App : Application
{
    protected override async void OnStartup(StartupEventArgs e)
    {
        base.OnStartup(e);
        DispatcherUnhandledException += (_, ex) =>
        {
            MessageBox.Show(ex.Exception.Message, "Ошибка", MessageBoxButton.OK, MessageBoxImage.Error);
            ex.Handled = true;
        };
        var dataDir = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "NexusPs4Manager");
        Directory.CreateDirectory(dataDir);
        var repo = SqliteGameRepository.OpenFile(Path.Combine(dataDir, "catalog.db"));
        if (e.Args.Contains("--demo")) await DemoData.SeedAsync(repo);

        var shell = new ShellViewModel(repo);
        var window = new MainWindow { DataContext = shell };
        window.Show();
        await shell.InitializeAsync();
    }
}
