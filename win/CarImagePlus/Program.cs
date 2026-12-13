using System;
using System.Threading;
using System.Windows.Forms;
using CarImagePlus.Core;
using CarImagePlus.UI;

namespace CarImagePlus
{
    internal static class Program
    {
        [STAThread]
        private static void Main()
        {
            using var single = new Mutex(true, "Car-Image-Plus-DeathWalkeR", out bool first);
            if (!first)
            {
                MessageBox.Show("Car Image Plus " + L.T("e' gia' aperto.", "is already open."), "Car Image Plus", MessageBoxButtons.OK, MessageBoxIcon.Information);
                return;
            }
            Application.SetHighDpiMode(HighDpiMode.PerMonitorV2);
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            Application.SetUnhandledExceptionMode(UnhandledExceptionMode.CatchException);
            Application.ThreadException += (s, e) =>
            {
                Log.Write("ERRORE imprevisto (interfaccia): " + e.Exception);
                MessageBox.Show(e.Exception.Message, "Car Image Plus", MessageBoxButtons.OK, MessageBoxIcon.Error);
            };
            AppDomain.CurrentDomain.UnhandledException += (s, e) => Log.Write("ERRORE imprevisto: " + e.ExceptionObject);
            Application.Run(new MainForm());
        }
    }
}
