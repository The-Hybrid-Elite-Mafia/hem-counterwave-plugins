// what the guard's numbers look like, second by second, for bass and hum
#include "HumGuard.h"
#include "core/lab/DegradationLab.h"
#include <functional>
#include <string>
#include <random>
using V=std::vector<double>;const double fs=48000,T=6.283185307179586;using hem::hum::HumGuard;
V song(int kind,int n){V m(n);if(kind==1){const double p[]={146.8,196,220,293.7};for(int s=0,k=0;s<n;s+=24000,++k)for(int i=0;i<24000&&s+i<n;++i){double f=std::min(1.,(24000-i)/2400.);for(int h=1;h<9;++h)m[s+i]+=.12*f*std::exp(-i/9000.)*std::sin(T*p[k%4]*h*i/fs)/h;}}
 if(kind==2){auto a=cw::lab::makeClean(cw::lab::Material::Mix,fs,n/fs,31);m.assign(a.begin(),a.begin()+n);}
 if(kind==3){auto a=cw::lab::makeClean(cw::lab::Material::Mix,fs,n/fs,31);std::mt19937 g(3);double nt[]={55,65.4,73.4,49,61.7,82.4};for(int i=0;i<n;++i){double t=i/fs,u=std::fmod(t,.5),b=std::fmod(t,.75);int k=int(t/.75)*7%6;m[i]=.5*a[i]+.35*std::sin(T*(48*u+3*(1-std::exp(-25*u))))*std::exp(-9*u)+.2*std::exp(-1.5*b)*std::min(1.,b*200)*std::min(1.,(.75-b)*100)*(std::sin(T*nt[k]*b)+.4*std::sin(2*T*nt[k]*b));}}
 return m;}
struct B{const char*n;std::function<double(double,double)>f;};
double nt(double t,double f,double per,double len,double tau){double u=std::fmod(t,per);if(u>=len)return 0;double e=std::min({1.,u*200,(len-u)*200})*(tau>0?std::exp(-u/tau):1);double s=0;for(int h=1;h<5;++h)s+=std::sin(T*f*h*u)/(h*h);return e*s;}
std::vector<B> bass={{"held, rests at both ends",[](double t,double f){return t<1||t>39?0:nt(t-1,f,1e9,38,0);}},{"8 s notes 0.2 gap",[](double t,double f){return nt(t,f,8.2,8,0);}},{"3 s notes 0.05 gap",[](double t,double f){return nt(t,f,3.05,3,0);}},{"808 ringing into next",[](double t,double f){return nt(t,f,2,2,.8);}},{"808 long tail",[](double t,double f){return nt(t,f,4,4,2.);}},{"notes change pitch",[](double t,double f){const double r[]={1,1.122,.891,1,1.335};int k=int(t/2);return nt(t,f*r[k%5],2,1.98,0);}},{"slow swell",[](double t,double f){return nt(t,f,1e9,1e8,0)*(.7+.3*std::sin(T*t/6));}},{"FLAT first to last",[](double t,double f){return nt(t,f,1e9,1e8,0);}}};
double hm(double t,double f){double s=0;for(int k:{1,2,3,5})s+=std::sin(T*k*f*t+k)*(k==1?1:k==2?.5:k==3?.35:.2);return s;}
std::vector<B> hums={{"HUM steady",hm},{"HUM drift",[](double t,double f){return hm(t+.02/f*60/T*(1-std::cos(T*t/60)),f);}},{"HUM one 0.1 s dropout",[](double t,double f){return t>14&&t<14.1?0:hm(t,f);}},{"HUM one 0.5 s dropout",[](double t,double f){return t>14&&t<14.5?0:hm(t,f);}},{"HUM off by 0.1 Hz",[](double t,double f){return hm(t,f+.1);}}};
