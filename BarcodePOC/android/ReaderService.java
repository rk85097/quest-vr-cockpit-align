package local.cockpitalign.qrtest;

import android.app.*;
import android.content.Intent;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.IntentFilter;
import android.content.pm.ServiceInfo;
import android.graphics.ImageFormat;
import android.graphics.Rect;
import android.hardware.camera2.*;
import android.hardware.camera2.params.StreamConfigurationMap;
import android.media.Image;
import android.media.ImageReader;
import android.media.AudioManager;
import android.media.ToneGenerator;
import android.os.*;
import android.util.Log;
import android.util.Size;
import com.google.zxing.*;
import com.google.zxing.common.HybridBinarizer;
import com.google.zxing.qrcode.QRCodeReader;
import java.io.FileOutputStream;
import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.util.Arrays;
import java.util.Collections;
import java.util.EnumMap;
import java.util.Map;
import java.util.UUID;

public class ReaderService extends Service {
    static volatile String status = "Point the headset at card A and start the test.";
    static volatile boolean showAimView;
    static volatile android.graphics.Bitmap aimView;
    static volatile String aimText="Point the headset at the printed B on the left wall.";
    static volatile boolean temporary;
    private int candidates;
    private long lastAimReport;
    private final String run = UUID.randomUUID().toString().substring(0, 8);
    private final QRCodeReader decoder = new QRCodeReader();
    private final Map<DecodeHintType,Object> hints = new EnumMap<>(DecodeHintType.class);
    private Handler camera;
    private HandlerThread thread;
    private CameraDevice device;
    private CameraCaptureSession capture;
    private ImageReader reader;
    private byte[] pixels;
    private long frames, nextDecode, nextHeartbeat, lastRead, lastImage;
    private String lastCard = "-", error;
    private volatile boolean stopping;
    private ToneGenerator tones;
    private android.media.MediaPlayer voice;
    private final BroadcastReceiver cue = new BroadcastReceiver() {
        public void onReceive(Context context, Intent intent) {
            String word=intent.getStringExtra("prompt");
            if (word!=null && word.matches("seat|front|left|reset|done|returnvr|inspect|retryfront|retryleft|stop|checkleft|seenleft|missing[bB]|missing[aA]")) {
                try (android.content.res.AssetFileDescriptor file=getAssets().openFd(word+".wav")) {
                    if(voice!=null) voice.release();
                    voice=new android.media.MediaPlayer();
                    voice.setDataSource(file.getFileDescriptor(),file.getStartOffset(),file.getLength());
                    voice.prepare(); voice.start(); event("SPOKEN "+word);
                } catch(Exception e) {event("VOICE_ERROR "+e);}
            } else {
                if (tones != null) tones.startTone(ToneGenerator.TONE_DTMF_A, 900);
                event("CUE");
            }
        }
    };
    private void event(String msg) {
        if (temporary && !msg.equals("START") && !msg.equals("STREAM") && !msg.startsWith("CAL ")
                && !msg.startsWith("POINTS ") && !msg.startsWith("POINTSB ") && !msg.startsWith("ERROR ")) return;
        String line = run + " " + System.currentTimeMillis() + " " + SystemClock.elapsedRealtime() + " " + msg;
        if (!temporary) Log.i("CockpitQR", line);
        try (FileOutputStream f = openFileOutput("last-run.txt", MODE_APPEND)) {
            f.write((line + "\n").getBytes(StandardCharsets.UTF_8));
        } catch (Exception ex) { Log.w("CockpitQR", "Cannot save local test log", ex); }
    }
    private void fail(String why) {
        if (stopping || error != null) return;
        error = why;
        status = "Reader stopped. " + why;
        event("ERROR " + why);
        stopSelf();
    }
    @Override public void onCreate() {
        super.onCreate();
        NotificationManager nm = getSystemService(NotificationManager.class);
        nm.createNotificationChannel(new NotificationChannel("test", "Cockpit QR test", NotificationManager.IMPORTANCE_LOW));
        Notification notification = new Notification.Builder(this, "test").setSmallIcon(android.R.drawable.ic_menu_camera)
            .setContentTitle("Cockpit QR test").setContentText("Reading printed A/B cards for up to eight minutes").build();
        startForeground(1, notification, ServiceInfo.FOREGROUND_SERVICE_TYPE_CAMERA);
        deleteFile("last-run.txt");
        event("START");
        status = "Opening Quest passthrough camera…";
        thread = new HandlerThread("QR reader");
        thread.start();
        camera = new Handler(thread.getLooper());
        try { tones = new ToneGenerator(AudioManager.STREAM_MUSIC, 85); } catch (RuntimeException ignored) {}
        registerReceiver(cue, new IntentFilter("local.cockpitalign.qrtest.CUE"),
            "android.permission.DUMP", null, Context.RECEIVER_EXPORTED);
        hints.put(DecodeHintType.TRY_HARDER, Boolean.TRUE);
        hints.put(DecodeHintType.NEED_RESULT_POINT_CALLBACK,(ResultPointCallback)p -> candidates++);
        camera.post(this::openCamera);
        camera.postDelayed(() -> { event("TIME_LIMIT"); stopSelf(); }, 8 * 60 * 1000L);
    }
    private Integer meta(CameraCharacteristics ch, String key) {
        try { return ch.get(new CameraCharacteristics.Key<Integer>("com.meta.extra_metadata." + key, Integer.class)); }
        catch (IllegalArgumentException unused) { return null; }
    }
    private void openCamera() {
        try {
            CameraManager manager = getSystemService(CameraManager.class);
            String selected = null;
            for (String id : manager.getCameraIdList()) {
                CameraCharacteristics ch = manager.getCameraCharacteristics(id);
                if (!Integer.valueOf(0).equals(meta(ch, "camera_source"))) continue;
                if (selected == null) selected = id;
                if (Integer.valueOf(0).equals(meta(ch, "position"))) { selected = id; break; }
            }
            if (selected == null) { fail("No Meta passthrough RGB camera available"); return; }
            StreamConfigurationMap map = manager.getCameraCharacteristics(selected).get(CameraCharacteristics.SCALER_STREAM_CONFIGURATION_MAP);
            Size[] sizes = map == null ? null : map.getOutputSizes(ImageFormat.YUV_420_888);
            if (sizes == null || sizes.length == 0) { fail("Camera has no YUV output"); return; }
            CameraCharacteristics ch=manager.getCameraCharacteristics(selected);
            Rect active=ch.get(CameraCharacteristics.SENSOR_INFO_ACTIVE_ARRAY_SIZE);
            Rect pre=ch.get(CameraCharacteristics.SENSOR_INFO_PRE_CORRECTION_ACTIVE_ARRAY_SIZE);
            if (active==null || !active.equals(pre) || !Arrays.asList(sizes).contains(new Size(active.width(),active.height()))) {
                fail("Full calibration image size unavailable"); return;
            }
            Size size=new Size(active.width(),active.height());
            float[] k=ch.get(CameraCharacteristics.LENS_INTRINSIC_CALIBRATION);
            float[] q=ch.get(CameraCharacteristics.LENS_POSE_ROTATION), t=ch.get(CameraCharacteristics.LENS_POSE_TRANSLATION);
            if(k==null || q==null || t==null || active.left!=0 || active.top!=0) { fail("Camera calibration unavailable"); return; }
            event("CAL size="+size+" K="+Arrays.toString(k)+" Q="+Arrays.toString(q)+" T="+Arrays.toString(t)
                +" distortion="+Arrays.toString(ch.get(CameraCharacteristics.LENS_DISTORTION))
                +" poseRef="+ch.get(CameraCharacteristics.LENS_POSE_REFERENCE)+" clock="+ch.get(CameraCharacteristics.SENSOR_INFO_TIMESTAMP_SOURCE));
            reader = ImageReader.newInstance(size.getWidth(), size.getHeight(), ImageFormat.YUV_420_888, 3);
            reader.setOnImageAvailableListener(this::readImage, camera);
            event("OPEN id=" + selected + " size=" + size);
            manager.openCamera(selected, new CameraDevice.StateCallback() {
                public void onOpened(CameraDevice d) {
                    if (stopping) { d.close(); return; }
                    device = d; beginCapture();
                }
                public void onDisconnected(CameraDevice d) { d.close(); fail("Camera disconnected"); }
                public void onError(CameraDevice d, int code) { d.close(); fail("Camera error " + code); }
            }, camera);
        } catch (Exception ex) { fail(ex.toString()); }
    }
    private void beginCapture() {
        try {
            device.createCaptureSession(Collections.singletonList(reader.getSurface()), new CameraCaptureSession.StateCallback() {
                public void onConfigured(CameraCaptureSession session) {
                    if (stopping) { session.close(); return; }
                    capture = session;
                    try {
                        CaptureRequest.Builder b = device.createCaptureRequest(CameraDevice.TEMPLATE_PREVIEW);
                        b.addTarget(reader.getSurface());
                        b.set(CaptureRequest.SCALER_CROP_REGION,new Rect(0,0,reader.getWidth(),reader.getHeight()));
                        b.set(CaptureRequest.SCALER_ROTATE_AND_CROP,CaptureRequest.SCALER_ROTATE_AND_CROP_NONE);
                        session.setRepeatingRequest(b.build(), new CameraCaptureSession.CaptureCallback() {
                            private boolean seen;
                            @Override public void onCaptureCompleted(CameraCaptureSession s,CaptureRequest req,TotalCaptureResult res) {
                                Rect crop=res.get(CaptureResult.SCALER_CROP_REGION);
                                if (crop!=null && !crop.equals(new Rect(0,0,reader.getWidth(),reader.getHeight()))) {
                                    fail("Unexpected camera crop "+crop);return;
                                }
                                if(!seen){event("CROP "+crop);seen=true;}
                            }
                        }, camera);
                        event("STREAM"); status = "Reader active. Show card A.";
                    } catch (Exception ex) { fail(ex.toString()); }
                }
                public void onConfigureFailed(CameraCaptureSession session) { fail("Camera session configuration failed"); }
            }, camera);
        } catch (Exception ex) { fail(ex.toString()); }
    }
    static volatile String requestedCard;
    private Result readCode(int w,int h) {
        // A nearby panel or graphic elsewhere in the room can distract the
        // finder search. Retry the central field with its original pixels.
        String wanted=requestedCard;
        for(int margin:(wanted==null ? new int[]{0, 1, 2} : new int[]{2, 1, 0})) {
            int left=margin*w/8,top=margin*h/8;
            BinaryBitmap bitmap=new BinaryBitmap(new HybridBinarizer(
                new PlanarYUVLuminanceSource(pixels,w,h,left,top,w-2*left,h-2*top,false)));
            try {
                Result found=decoder.decode(bitmap,hints);
                if (!found.getText().equals("https://example.org/#A") && !found.getText().equals("https://example.org/#B")) continue;
                if(wanted!=null && !found.getText().endsWith("#"+wanted)) continue;
                ResultPoint[] points=found.getResultPoints();
                if(margin!=0 && points!=null) for(int i=0;i<points.length;i++)
                    points[i]=new ResultPoint(left+points[i].getX(),top+points[i].getY());
                return found;
            } catch(ReaderException ignored) {} finally {decoder.reset();}
        }
        return null;
    }
    private void aimFeedback(int w,int h,long now,String card,boolean measured) {
        int lo=255,hi=0; long sum=0; int count=0;
        if(now-lastAimReport>=1800) {
            for(int y=h/8;y<7*h/8;y+=16) for(int x=w/8;x<7*w/8;x+=16) {
                int val=pixels[y*w+x]&255;lo=Math.min(lo,val);hi=Math.max(hi,val);sum+=val;count++;
            }
            event("QUALITY luma="+sum/Math.max(count,1)+" range="+lo+","+hi+" finderHits="+candidates);
            lastAimReport=now;
        }
        if(!showAimView) return;
        int side=320;
        int[] gray=new int[side*side];
        for(int y=0;y<side;y++) for(int x=0;x<side;x++) {
            int val=pixels[(y*h/side)*w+x*w/side]&255;
            gray[y*side+x]=0xff000000 | val*0x10101;
        }
        aimView=android.graphics.Bitmap.createBitmap(gray,side,side,android.graphics.Bitmap.Config.ARGB_8888);
        aimText=card==null?"Aim the headset so all of B is inside this live image.":
            "Card "+card+(measured?"  •  Pose points found":"  •  Move the code closer to the image center");
    }
    private void readImage(ImageReader source) {
        if (stopping) return;
        try (Image image = source.acquireLatestImage()) {
            if (image == null || image.getTimestamp() <= lastImage) return;
            lastImage = image.getTimestamp();
            frames++;
            long now = SystemClock.elapsedRealtime();
            if (now >= nextHeartbeat) {
                event("FRAMES " + frames + " image=" + lastImage);
                nextHeartbeat = now + 2000;
            }
            if (now < nextDecode) return;
            nextDecode = now + 250;
            int w = image.getWidth(), h = image.getHeight();
            Image.Plane y = image.getPlanes()[0];
            if (y.getPixelStride() != 1) { fail("Unsupported luminance pixel stride"); return; }
            ByteBuffer buffer = y.getBuffer();
            int base = buffer.position();
            if (pixels == null || pixels.length != w*h) pixels = new byte[w*h];
            for (int row=0; row<h; row++) {
                buffer.position(base + row*y.getRowStride());
                buffer.get(pixels, row*w, w);
            }
            candidates=0;
            Result result=readCode(w,h);
            String text = result==null ? "" : result.getText();
            String card = text.equals("https://example.org/#A") ? "A" : text.equals("https://example.org/#B") ? "B" : null;
            boolean measured=false;
            if (card!=null) {
                String points=CardCorners.measure(card,pixels,w,h,result.getResultPoints());
                if(points!=null) {
                    event(("A".equals(card)?"POINTS ":"POINTSB ")+lastImage+points);
                    measured=true;
                }
            }
            aimFeedback(w,h,now,card,measured);
            if (card != null && (!card.equals(lastCard) || now-lastRead >= 1000)) {
                lastCard = card; lastRead = now;
                event("CARD " + card + " frame=" + frames + " image=" + lastImage);
                status = "Saw card " + card + ". Reader active.";
            }
        } catch (RuntimeException ex) { fail(ex.toString()); }
        finally { decoder.reset(); }
    }
    @Override public int onStartCommand(Intent i, int flags, int id) { return START_NOT_STICKY; }
    @Override public IBinder onBind(Intent intent) { return null; }
    @Override public void onDestroy() {
        stopping = true;
        aimView=null;
        unregisterReceiver(cue);
        if(tones!=null) tones.release();
        if(voice!=null) voice.release();
        camera.removeCallbacksAndMessages(null);
        camera.post(() -> {
            if (capture != null) capture.close();
            if (device != null) device.close();
            if (reader != null) reader.close();
            event("END frames=" + frames);
            if (temporary) deleteFile("last-run.txt");
            if (error == null) status = "Reader stopped. Select Start to run again.";
            thread.quitSafely();
        });
        stopForeground(STOP_FOREGROUND_REMOVE);
        super.onDestroy();
    }
}
