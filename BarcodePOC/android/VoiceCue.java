package local.cockpitalign.qrtest;

import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.res.AssetFileDescriptor;
import android.media.MediaPlayer;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;

/** USB-shell spoken guidance, including while the camera service is stopped. */
public class VoiceCue extends BroadcastReceiver {
    private static Runnable finishPrevious;
    @Override public void onReceive(Context context, Intent intent) {
        String word = intent.getStringExtra("prompt");
        if (word == null || !word.matches("qr(seat|tune|a|b|missinga|missingb|review|saved|face|inspect|failed|off|verified|cancel|scan|flying|mismatch|unsteady|forward|origin)")) return;
        if ("qra".equals(word)) ReaderService.requestedCard="A";
        if ("qrb".equals(word)) ReaderService.requestedCard="B";
        if (finishPrevious != null) finishPrevious.run();
        PendingResult pending = goAsync();
        Handler handler = new Handler(Looper.getMainLooper());
        MediaPlayer player = new MediaPlayer();
        Runnable finish = new Runnable() {
            boolean closed;
            public void run() {
                if (closed) return;
                closed = true;
                handler.removeCallbacks(this);
                player.release();
                pending.finish();
                finishPrevious = null;
            }
        };
        finishPrevious = finish;
        try (AssetFileDescriptor asset = context.getAssets().openFd(word + ".wav")) {
            player.setDataSource(asset.getFileDescriptor(),asset.getStartOffset(),asset.getLength());
            player.setOnCompletionListener(p -> finish.run());
            player.setOnErrorListener((p,w,e) -> { finish.run(); return true; });
            player.prepare();
            player.start();
            handler.postDelayed(finish, 9000);
        } catch (Exception e) {
            Log.w("CockpitQR","Cannot play " + word,e);
            finish.run();
        }
    }
}
