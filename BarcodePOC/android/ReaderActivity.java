package local.cockpitalign.qrtest;

import android.Manifest;
import android.app.Activity;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.os.Bundle;
import android.os.Handler;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.TextView;
import android.widget.ImageView;

public class ReaderActivity extends Activity {
    private static final String HEADSET = "horizonos.permission.HEADSET_CAMERA";
    private final Handler ui = new Handler();
    private TextView status;
    private ImageView preview;
    private final Runnable update = new Runnable() {
        public void run() {
            status.setText(preview==null?ReaderService.status:ReaderService.aimText);
            if(preview!=null) preview.setImageBitmap(ReaderService.aimView);
            ui.postDelayed(this, 250);
        }
    };
    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        LinearLayout column = new LinearLayout(this);
        column.setPadding(32, 32, 32, 32);
        column.setOrientation(LinearLayout.VERTICAL);
        status = new TextView(this);
        status.setTextSize(23);
        column.addView(status);
        if(getIntent().getBooleanExtra("aim",false)) {
            preview=new ImageView(this);
            preview.setScaleType(ImageView.ScaleType.FIT_CENTER);
            column.addView(preview,new LinearLayout.LayoutParams(-1,0,1));
        }
        Button start = new Button(this);
        start.setText("Start card measurement (8 min)");
        start.setOnClickListener(v -> startTest());
        column.addView(start);
        Button stop = new Button(this);
        stop.setText("Stop reader");
        stop.setOnClickListener(v -> stopService(new Intent(this, ReaderService.class)));
        column.addView(stop);
        setContentView(column);
    }
    private void startTest() {
        ReaderService.temporary=getIntent().getBooleanExtra("temporary",false);
        if (checkSelfPermission(Manifest.permission.CAMERA) != PackageManager.PERMISSION_GRANTED ||
                checkSelfPermission(HEADSET) != PackageManager.PERMISSION_GRANTED) {
            requestPermissions(new String[]{Manifest.permission.CAMERA, HEADSET}, 1);
        } else startForegroundService(new Intent(this, ReaderService.class));
    }
    @Override public void onRequestPermissionsResult(int code, String[] names, int[] grants) {
        super.onRequestPermissionsResult(code, names, grants);
        if (code != 1) return;
        if (checkSelfPermission(Manifest.permission.CAMERA) == PackageManager.PERMISSION_GRANTED &&
                checkSelfPermission(HEADSET) == PackageManager.PERMISSION_GRANTED)
            startForegroundService(new Intent(this, ReaderService.class));
        else ReaderService.status = "Camera permission is needed. Grant access, then select Start.";
    }
    @Override public void onResume() {
        super.onResume();
        ReaderService.showAimView=preview!=null;
        ui.post(update);
        if (getIntent().getBooleanExtra("begin", false)) {
            getIntent().removeExtra("begin");
            ui.post(this::startTest);
        }
    }
    @Override public void onPause() { ReaderService.showAimView=false; ui.removeCallbacks(update); super.onPause(); }
}
