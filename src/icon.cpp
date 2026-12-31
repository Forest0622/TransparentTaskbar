#include <windows.h>
#include <cstdio>
#include <cmath>
#include <algorithm>
#include <vector>
#include <cstdint>
// Two overlapping glass panes. The dark rim keeps the silhouette legible on bright wallpapers.
#pragma pack(push,2)
struct Entry { BYTE w,h,colors,zero; WORD planes,depth; DWORD size,offset; };
#pragma pack(pop)
static bool pane(double x,double y,double cx,double cy) {
    double a=std::max(0.,std::abs(x-cx)-4.95), b=std::max(0.,std::abs(y-cy)-3.3);
    return a*a+b*b<2.5*2.5;
}
int main(){
    int sizes[]={16,20,24,32,40,48,64,128};
    FILE *f=fopen("TransparentTaskbar.ico","wb");
    WORD hdr[]={0,1,8}; fwrite(hdr,6,1,f);
    DWORD offset=6+8*sizeof(Entry);
    for(int s:sizes){
        DWORD size=40+s*s*4+((s+31)/32)*4*s;
        Entry e={(BYTE)s,(BYTE)s,0,0,1,32,size,offset};
        fwrite(&e,sizeof e,1,f); offset+=size;
    }
    for(int s:sizes){
        BITMAPINFOHEADER b={40,s,s*2,1,32}; fwrite(&b,40,1,f);
        for(int j=s-1;j>=0;j--)for(int i=0;i<s;i++){
            double r=0,g=0,blue=0,a=0;
            for(int v=0;v<8;v++)for(int u=0;u<8;u++){
                double x=24*(i+(u+.5)/8)/s, y=24*(j+(v+.5)/8)/s;
                auto back=pane(x,y,8.7,8.5),front=pane(x,y,15.3,15.5);
                if(!back && !front){
                    if(pane(x,y-.65,8.7,8.5)||pane(x,y-.65,15.3,15.5)){a+=.6;r+=5;g+=14;blue+=22;}
                    continue;
                }
                a++;
                if(front){
                    double t=(y-9)/13;
                    r+=back?205:111-88*t;g+=back?255:244-67*t;blue+=back?251:233-43*t;
                    if(!back && y>16.8 && y<18.6 && x>10.7 && x<19.9){r-=52;g-=114;blue-=82;}
                }else{r+=135-3*y;g+=188-3*y;blue+=255;}
            }
            BYTE pixel[4]={(BYTE)(a?blue/a:0),(BYTE)(a?g/a:0),(BYTE)(a?r/a:0),(BYTE)(255*a/64+.5)};
            fwrite(pixel,4,1,f);
        }
        std::vector<char> mask(((s+31)/32)*4*s);fwrite(mask.data(),mask.size(),1,f);
    }
    fclose(f);
}

