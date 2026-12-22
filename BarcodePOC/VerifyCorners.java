package local.cockpitalign.qrtest;

import com.google.zxing.*;
import com.google.zxing.common.HybridBinarizer;
import com.google.zxing.qrcode.QRCodeReader;
import java.awt.image.BufferedImage;
import javax.imageio.ImageIO;
import java.io.File;

class VerifyCorners {
    public static void main(String[] args) throws Exception {
        BufferedImage im=ImageIO.read(new File(args[0]));
        int w=im.getWidth(),h=im.getHeight();
        byte[] pixels=new byte[w*h];
        for(int y=0;y<h;y++) for(int x=0;x<w;x++) pixels[y*w+x]=(byte)im.getRaster().getSample(x,y,0);
        Result result=new QRCodeReader().decode(new BinaryBitmap(new HybridBinarizer(
            new PlanarYUVLuminanceSource(pixels,w,h,0,0,w,h,false))));
        String card=args.length==2?args[1]:"A";
        if(!("https://example.org/#"+card).equals(result.getText())) throw new Exception("Wrong payload");
        String samples=CardCorners.measure(card,pixels,w,h,result.getResultPoints());
        if(samples==null) throw new Exception("Insufficient features");
        System.out.println(samples.trim());
    }
}
