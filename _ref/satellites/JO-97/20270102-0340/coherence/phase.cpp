#include <cstdio>
#include <cmath>
#include <cstring>
#include <cstdlib>

struct Meter {
    double p=0,q=0,c=0,s=0;
    int n=0,bad=0;

    void add(double a,double b,double x,double y,double theta) {
        double z=x*a+y*b,w=y*a-x*b,t=cos(theta),u=sin(theta);
        n++;
        p+=a*a+b*b;
        q+=x*x+y*y;
        c+=z*t+w*u;
        s+=w*t-z*u;
        bad+=z*t+w*u<0;
    }
    void report(double f) {
        printf("f=%g n=%d r=%.10f phase_deg=%.7g gain_dB=%.7g neg_dot=%d\n",
               f,n,hypot(c,s)/sqrt(p*q),atan2(s,c)*180./3.14159265359,10*log10(q/p),bad);
    }
};

void get(FILE *f,double *v) {
    char row[2048];
    if(!fgets(row,sizeof(row),f)) {
        v[9]=0;
        return;
    }
    int i=0;
    for(char*p=strtok(row,"\t");p;p=strtok(NULL,"\t"))v[i++]=atof(p);
}

void compare(const char* projection,double shift) {
    char path[100];
    snprintf(path,sizeof(path),"%s/capture.tsv",projection);
    FILE *a=fopen("VA-raw/capture.tsv","r"),*b=fopen(path,"r"),
         *x=fopen("VA-raw/capture.f32le","rb");
    snprintf(path,sizeof(path),"%s/capture.f32le",projection);
    FILE*y=fopen(path,"rb");
    if(!a||!b||!x||!y) {
        puts("missing");
        return;
    }
    const double r=6.283185307179586/48000.;
    double u[27],v[27];
    get(a,u);
    get(b,v);
    double phase=0;
    double offs[5]={-2700.,-2300.,-1900.,-1500.,-1000.};
    Meter sums[5],first,last,moving;
    int prev=0,blocks=0;
    float l[2400],h[2400];
    double win[2400];
    for(int i=0;i<2400;i++)win[i]=.5-.5*cos(6.283185307179586*i/2400.);
    while(true) {
        get(a,u);
        get(b,v);
        int n=int(u[9]);
        if(!n)break;
        if(n>2400||v[9]!=u[9]||fread(l,4,n,x)!=n||fread(h,4,n,y)!=n) {
            puts("bad");
            return;
        }
        double delta=v[11]-u[11]+shift;
        if(!blocks)phase=remainder((delta-12000.)*2048.+12000.*u[1],48000.);
        if(n==2400)for(int k=0;k<5;k++) {
            double w=(u[26]+offs[k])*r,z=w+delta*r;
            double xa=0,xb=0,ya=0,yb=0;
            double c0=cos(w),s0=-sin(w),c1=cos(z),s1=-sin(z),cr=1,sr=0,cj=1,sj=0;
            for(int i=0;i<n;i++) {
                double t=win[i];
                xa+=cr*l[i]*t;
                xb+=sr*l[i]*t;
                ya+=cj*h[i]*t;
                yb+=sj*h[i]*t;
                double p=cr*c0-sr*s0,q=cj*c1-sj*s1;
                sr=sr*c0+cr*s0;
                sj=sj*c1+cj*s1;
                cr=p;
                cj=q;
            }
            sums[k].add(xa,xb,ya,yb,phase*r);
            if(k==2) {
                if(blocks<3390)first.add(xa,xb,ya,yb,phase*r);
                else last.add(xa,xb,ya,yb,phase*r);
                if(prev!=int(delta))moving.add(xa,xb,ya,yb,phase*r);
            }
        }
        phase=remainder(phase+delta*n,48000.);
        prev=int(delta);
        blocks++;
    }
    printf("projection=%s blocks=%d\n",projection,blocks);
    for(int k=0;k<5;k++)sums[k].report(offs[k]);
    puts("first half, second half and moving-dial blocks at -1900 Hz");
    first.report(-1900);
    last.report(-1900);
    moving.report(-1900);
    fclose(a);
    fclose(b);
    fclose(x);
    fclose(y);
}
