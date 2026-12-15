using System; using System.Text; using System.Drawing; using System.Runtime.InteropServices;
public class U {
 [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr FindWindowW(string cls, string title);
 [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
 [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
 [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
 [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref POINT p);
 [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
 [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
 [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
 [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
 [DllImport("user32.dll")] public static extern bool GetCursorPos(out POINT p);
 [DllImport("user32.dll")] public static extern int GetSystemMetrics(int i);
 [DllImport("user32.dll")] public static extern int GetWindowLong(IntPtr h, int i);
 [DllImport("user32.dll")] public static extern void mouse_event(uint f, int dx, int dy, uint d, UIntPtr e);
 public struct RECT { public int l,t,r,b; } public struct POINT { public int x,y; }
 public static void Shot(string path, int x, int y, int w, int h, int outw) {
   using (var b = new Bitmap(w,h)) { using (var g = Graphics.FromImage(b)) g.CopyFromScreen(x,y,0,0,new Size(w,h));
     int oh = h*outw/w; using (var s = new Bitmap(b, new Size(outw, oh))) s.Save(path, System.Drawing.Imaging.ImageFormat.Png); } }
}

