#define main other
#include "../../test_render_keeps_music.cpp"
#undef main
#include "engines/hum/HumGuard.h"
void show(const char*n,const Mono&d,double base,std::initializer_list<int> hs){hem::hum::HumGuard q;q.prepare(48000);q.setBase(base);q.setProof(std::min(10.,.6*d.size()/48000));q.setWholeSong(true);std::vector<double> js;bool hum=false,bass=false;for(size_t i=0;i<d.size();++i){q.push(d[i],.1);if(i%9600==0)for(int h:hs){hum|=q.allows(h);if(h>6)continue;bass|=(int)q.line(h)==2;double a=q.lastJump(h);if(a>=0&&std::ranges::none_of(js,[&](double j){return std::abs(j-a)<.7;}))js.push_back(a);}}printf("%-34s hum %d bass %d jumps",n,hum,bass);for(double j:js)printf(" %.1f",j);puts("");}
int main(){char b[99];
for(double hz:{50.,60.})for(double u:{18.,24.,34.,20.}){size_t n=48000*(u==20?45:12);Mono m=labSong(n),h(n);for(size_t i=0;i<n;++i)for(int k=1;k<=5;++k)h[i]+=std::sin(kTwoPi*hz*k*(double)i/kFs+k)/k;double g=rms(m)*std::pow(10,-u/20)/rms(h);for(size_t i=0;i<n;++i)m[i]+=g*h[i];sprintf(b,"HUM %.0f %.0f under",hz,u);show(b,m,hz,{1,2,3,4,5});}
for(double hz:{60.,100.,120.})for(bool song:{false,true})for(double u:{10.,20.})for(double rest:{.06,.2}){size_t n=48000*20;Mono m=song?labSong(n):melody(n);double lv=rms(m)*std::sqrt(2/1.0664)*std::pow(10,-u/20);size_t to=48000*9,fr=to+rest*48000;for(size_t i=0;i<n;++i){if(i>=to&&i<fr)continue;for(int h=1;h<=4;++h)m[i]+=lv/(h*h)*std::sin(h*(kTwoPi*hz*i/kFs+(i<to?0:1.9)));}sprintf(b,"BASS %.0f song %d -%.0f gap %.2f",hz,song,u,rest);int q=hz==60?1:2;show(b,m,hz==100?50:60,{q,2*q,3*q});}}
