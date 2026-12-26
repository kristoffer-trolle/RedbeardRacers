package com.redbeardracers.game;

import android.app.PendingIntent;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageInstaller;
import android.os.Build;
import java.io.File;
import java.io.FileInputStream;
import java.io.InputStream;
import java.io.OutputStream;

/** The app's only Java: hands a downloaded APK (src/net/update.c) to the system's installer, which asks the player.
 * state: 0 waiting, 1 installed, -1 refused or failed. */
public class Updater extends BroadcastReceiver {
    public static volatile int state;

    public static boolean install(Context c, String apk) {
        state = 0;
        try {
            PackageInstaller pi = c.getPackageManager().getPackageInstaller();
            for (PackageInstaller.SessionInfo old : pi.getMySessions()) pi.abandonSession(old.getSessionId());
            PackageInstaller.SessionParams p = new PackageInstaller.SessionParams(PackageInstaller.SessionParams.MODE_FULL_INSTALL);
            p.setAppPackageName(c.getPackageName());
            if (Build.VERSION.SDK_INT >= 31) /* setRequireUserAction(USER_ACTION_NOT_REQUIRED): no question where Android allows it */
                PackageInstaller.SessionParams.class.getMethod("setRequireUserAction", int.class).invoke(p, 2);
            int id = pi.createSession(p);
            PackageInstaller.Session s = pi.openSession(id);
            File f = new File(apk);
            try (InputStream in = new FileInputStream(f); OutputStream out = s.openWrite("game", 0, f.length())) {
                byte[] b = new byte[65536];
                for (int n; (n = in.read(b)) > 0;) out.write(b, 0, n);
                s.fsync(out);
            }
            int flags = PendingIntent.FLAG_UPDATE_CURRENT | (Build.VERSION.SDK_INT >= 31 ? 0x02000000 : 0); /* (FLAG_MUTABLE) */
            s.commit(PendingIntent.getBroadcast(c, id, new Intent(c, Updater.class), flags).getIntentSender());
            s.close();
            return true;
        } catch (Exception e) {
            android.util.Log.e("brw", "update: the installer", e);
            state = -1;
            return false;
        }
    }

    @Override
    public void onReceive(Context c, Intent i) {
        int st = i.getIntExtra(PackageInstaller.EXTRA_STATUS, PackageInstaller.STATUS_FAILURE);
        android.util.Log.i("brw", "update: installer status " + st + " " + i.getStringExtra(PackageInstaller.EXTRA_STATUS_MESSAGE));
        if (st == PackageInstaller.STATUS_PENDING_USER_ACTION) {
            Intent ask = i.getParcelableExtra(Intent.EXTRA_INTENT);
            if (ask != null) c.startActivity(ask.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
        } else {
            state = st == PackageInstaller.STATUS_SUCCESS ? 1 : -1;
        }
    }
}
