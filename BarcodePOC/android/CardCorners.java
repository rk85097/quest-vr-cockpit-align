package local.cockpitalign.qrtest;

import com.google.zxing.ResultPoint;
import com.google.zxing.common.PerspectiveTransform;

// Saddle points of the two printed 25-module symbols.
final class CardCorners {
    private static final String[] A = {
        "1111111010000101101111111","1000001001010010101000001","1011101001111000001011101",
        "1011101010100110101011101","1011101011110111101011101","1000001010000000001000001",
        "1111111010101010101111111","0000000011010010000000000","1000101110111011011111001",
        "0111110011001011010011010","1100001000110111011101100","1011100001101011010100110",
        "1010011111100010011101111","1001100110101111100010010","0010111000111101110111100",
        "0000100010010011000110110","1100111101001101111111100","0000000010100110100010000",
        "1111111011000000101010000","1000001000001010100011111","1011101011010110111111111",
        "1011101000101010011100111","1011101001011111111001010","1000001000010100001111110",
        "1111111011101101011000111"
    };
    private static final String[] B = {
        "1111111010101010101111111","1000001011101110101000001","1011101000011101001011101",
        "1011101011010110001011101","1011101001000011101011101","1000001000101010101000001",
        "1111111010101010101111111","0000000011000001100000000","1011011100011001101001011",
        "1011100001100100010100010","1010101100001100111110000","1010100110100110000001100",
        "1001111110010101011010111","0101010100110011111110001","0100111001001000100010110",
        "1001010101101011111110001","0010101011110001111111111","0000000011001100100010101",
        "1111111010111100101010111","1000001011101011100010011","1011101001011100111111010",
        "1011101011101101011011111","1011101011111100011010110","1000001001100001011010100",
        "1111111011001010011111111"
    };

    private static double intensity(byte[] pixels, int w, double x, double y) {
        int i=(int)x, j=(int)y, k=j*w+i;
        double dx=x-i, dy=y-j;
        return (1-dy)*((1-dx)*(pixels[k]&255)+dx*(pixels[k+1]&255)) +
                dy*((1-dx)*(pixels[k+w]&255)+dx*(pixels[k+w+1]&255));
    }

    // Fit a local quadratic-free intersection using the image gradient normals.
    // Reject weak, one-dimensional, or displaced intersections.
    private static boolean refine(byte[] gray, int w, int h, float[] p, double module) {
        int radius=Math.max(2,Math.min(7,(int)(module*.54)));
        double x=p[0], y=p[1];
        for (int iter=0; iter<8; iter++) {
            if (x<radius+2 || y<radius+2 || x>=w-radius-3 || y>=h-radius-3) return false;
            double a=0,b=0,c=0,u=0,v=0;
            for (int j=-radius; j<=radius; j++) for (int i=-radius; i<=radius; i++) {
                double xx=x+i, yy=y+j, weight=Math.exp(-(i*i+j*j)/(double)(radius*radius));
                double gx=intensity(gray,w,xx+1,yy)-intensity(gray,w,xx-1,yy);
                double gy=intensity(gray,w,xx,yy+1)-intensity(gray,w,xx,yy-1);
                double aa=weight*gx*gx, bb=weight*gx*gy, cc=weight*gy*gy;
                a+=aa; b+=bb; c+=cc; u+=aa*i+bb*j; v+=bb*i+cc*j;
            }
            double det=a*c-b*b;
            if (a+c<600 || det < .025*(a+c)*(a+c)) return false;
            double dx=(c*u-b*v)/det,dy=(a*v-b*u)/det;
            x+=dx; y+=dy;
            if (Math.hypot(x-p[0],y-p[1])>module*.46) return false;
            if (Math.hypot(dx,dy)<.015) break;
        }
        p[0]=(float)x; p[1]=(float)y;
        return true;
    }

    static String measure(String card, byte[] gray,int w,int h,ResultPoint[] r) {
        String[] grid="A".equals(card)?A:B;
        if (r==null || r.length!=4) return null;
        ResultPoint bl=r[0],tl=r[1],tr=r[2],al=r[3];
        double module=Math.min(ResultPoint.distance(bl,tl),ResultPoint.distance(tl,tr))/18.;
        if (module<3.2) return null;
        PerspectiveTransform warp=PerspectiveTransform.quadrilateralToQuadrilateral(
            3.5f,21.5f,3.5f,3.5f,21.5f,3.5f,18.5f,18.5f,
            bl.getX(),bl.getY(),tl.getX(),tl.getY(),tr.getX(),tr.getY(),al.getX(),al.getY());
        StringBuilder out=new StringBuilder();
        int count=0;
        for (int y=1;y<25;y++) for (int x=1;x<25;x++) {
            char a=grid[y-1].charAt(x-1), b=grid[y-1].charAt(x);
            if (a==b || a!=grid[y].charAt(x) || b!=grid[y].charAt(x-1)) continue;
            float[] p={x,y, x-.45f,y-.45f, x+.45f,y-.45f, x-.45f,y+.45f, x+.45f,y+.45f};
            warp.transformPoints(p);
            boolean inside=true;
            for(int n=0;n<p.length;n+=2) if(!(p[n]>=1 && p[n]<w-2 && p[n+1]>=1 && p[n+1]<h-2)) inside=false;
            if(!inside) continue;
            double darkLight=(intensity(gray,w,p[4],p[5])+intensity(gray,w,p[6],p[7])-
                intensity(gray,w,p[2],p[3])-intensity(gray,w,p[8],p[9]))*.5;
            if ((a=='1'?darkLight:-darkLight)<22 || !refine(gray,w,h,p,module)) continue;
            out.append(' ').append(y*25+x).append(',').append(Math.round(p[0]*100))
                .append(',').append(Math.round(p[1]*100));
            count++;
        }
        return count>=12 ? out.toString() : null;
    }
}
