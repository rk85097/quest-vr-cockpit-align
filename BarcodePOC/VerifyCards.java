import com.google.zxing.BinaryBitmap;
import com.google.zxing.RGBLuminanceSource;
import com.google.zxing.common.HybridBinarizer;
import com.google.zxing.qrcode.QRCodeReader;
import java.awt.image.BufferedImage;
import java.io.File;
import javax.imageio.ImageIO;

class VerifyCards {
    public static void main(String[] args) throws Exception {
        BufferedImage page = ImageIO.read(new File(args[0]));
        int w = page.getWidth() / 2, h = page.getHeight();
        for (int i = 0; i < 2; i++) {
            int[] pixels = page.getRGB(i*w, 0, w, h, null, 0, w);
            RGBLuminanceSource luminance = new RGBLuminanceSource(w, h, pixels);
            String result = new QRCodeReader().decode(new BinaryBitmap(new HybridBinarizer(luminance))).getText();
            if (!result.equals("https://example.org/#" + (i == 0 ? "A" : "B")))
                throw new IllegalStateException("Incorrect card payload: " + result);
            System.out.println(result);
        }
    }
}
