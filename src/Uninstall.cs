using System;
using System.Diagnostics;
using System.IO;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Threading;
using System.Windows.Forms;
using Microsoft.Win32;

[assembly: AssemblyTitle("透明任务栏 卸载程序")]
[assembly: AssemblyProduct("透明任务栏")]
[assembly: AssemblyVersion("1.1.0.0")]
[assembly: AssemblyFileVersion("1.1.0.0")]

static class Program {
    const uint WM_CLOSE = 0x0010;
    const int MOVEFILE_DELAY_UNTIL_REBOOT = 0x4;

    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    static extern IntPtr FindWindowW(string lpClassName, string lpWindowName);

    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    static extern IntPtr PostMessageW(IntPtr hWnd, uint Msg, IntPtr wParam, IntPtr lParam);

    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern bool MoveFileExW(string lpExistingFileName, string lpNewFileName, int dwFlags);

    [STAThread]
    static void Main(string[] args) {
        Application.EnableVisualStyles();
        bool silent = args.Length > 0 && string.Equals(args[0], "/S", StringComparison.OrdinalIgnoreCase);

        if (!silent) {
            var res = MessageBox.Show(
                "确定要完全卸载 透明任务栏 (1.1.0) 并移除开机自启与配置吗？",
                "卸载 透明任务栏",
                MessageBoxButtons.YesNo,
                MessageBoxIcon.Question
            );
            if (res != DialogResult.Yes) return;
        }

        // 1. Gracefully ask running app to close & restore taskbar
        IntPtr hwnd = FindWindowW("QingLan.Tray.7904AD18", null);
        if (hwnd != IntPtr.Zero) {
            PostMessageW(hwnd, WM_CLOSE, IntPtr.Zero, IntPtr.Zero);
            for (int i = 0; i < 30; i++) {
                if (FindWindowW("QingLan.Tray.7904AD18", null) == IntPtr.Zero) break;
                Thread.Sleep(100);
            }
        }
        foreach (var p in Process.GetProcessesByName("透明任务栏")) {
            try {
                if (!p.WaitForExit(1500)) p.Kill();
            } catch { }
        }

        // 2. Remove auto-start & Start Menu shortcuts
        try {
            using (var rk = Registry.CurrentUser.OpenSubKey(@"Software\Microsoft\Windows\CurrentVersion\Run", true)) {
                if (rk != null) rk.DeleteValue("TransparentTaskbar", false);
            }
        } catch { }

        try {
            string startupLnk = Path.Combine(
                Environment.GetFolderPath(Environment.SpecialFolder.Startup),
                "透明任务栏.lnk"
            );
            if (File.Exists(startupLnk)) File.Delete(startupLnk);
        } catch { }

        try {
            string startMenuLnk = Path.Combine(
                Environment.GetFolderPath(Environment.SpecialFolder.Programs),
                "透明任务栏.lnk"
            );
            if (File.Exists(startMenuLnk)) File.Delete(startMenuLnk);
        } catch { }

        // 3. Remove app preference & Uninstall registry keys
        try { Registry.CurrentUser.DeleteSubKeyTree(@"Software\QingLan", false); } catch { }
        try { Registry.LocalMachine.DeleteSubKeyTree(@"SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\TransparentTaskbar", false); } catch { }
        try { Registry.CurrentUser.DeleteSubKeyTree(@"Software\Microsoft\Windows\CurrentVersion\Uninstall\TransparentTaskbar", false); } catch { }

        // 4. Clean %LOCALAPPDATA%\QingLan (delay delete if Brush DLL is locked by explorer.exe)
        string qingLanDir = Path.Combine(
            Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
            "QingLan"
        );
        if (Directory.Exists(qingLanDir)) {
            foreach (var file in Directory.GetFiles(qingLanDir)) {
                try { File.Delete(file); }
                catch {
                    try { MoveFileExW(file, null, MOVEFILE_DELAY_UNTIL_REBOOT); } catch { }
                }
            }
            try { Directory.Delete(qingLanDir, true); }
            catch {
                try { MoveFileExW(qingLanDir, null, MOVEFILE_DELAY_UNTIL_REBOOT); } catch { }
            }
        }

        // 5. Schedule self-deletion of install directory
        string installDir = Path.GetDirectoryName(Assembly.GetExecutingAssembly().Location);
        if (!string.IsNullOrEmpty(installDir) && Directory.Exists(installDir)) {
            try {
                var psi = new ProcessStartInfo {
                    FileName = "cmd.exe",
                    Arguments = "/c ping -n 3 127.0.0.1 >nul & rmdir /s /q \"" + installDir + "\"",
                    CreateNoWindow = true,
                    UseShellExecute = false,
                    WindowStyle = ProcessWindowStyle.Hidden
                };
                Process.Start(psi);
            } catch { }
        }

        if (!silent) {
            MessageBox.Show(
                "透明任务栏 已卸载完成。",
                "卸载完成",
                MessageBoxButtons.OK,
                MessageBoxIcon.Information
            );
        }
    }
}
