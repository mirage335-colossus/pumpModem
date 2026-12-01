#include <algorithm>
#include <array>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numbers>
#include <span>
#include <vector>

using Row=std::vector<double>;
using Space=std::array<Row,4>;
using Small=std::array<std::array<double,4>,4>;
constexpr double sample_rate=48000., spacing=31.25, center=4000.;

double dot(std::span<const double> a,std::span<const double> b) {
    double sum=0.;
    for(unsigned i=0;i<a.size();++i) sum+=a[i]*b[i];
    return sum;
}

Space tone(unsigned label,unsigned samples,unsigned rank) {
    const auto frequency=center+(double(label)-1.5)*spacing;
    Space basis;
    for(unsigned j=0;j<rank;++j) {
        auto& row=basis[j];row.resize(samples);
        for(unsigned i=0;i<samples;++i) {
            const auto t=(double(i)-.5*(samples-1))/sample_rate;
            const auto normalized=2.*t*sample_rate/(samples-1);
            const auto angle=2.*std::numbers::pi*frequency*t;
            row[i]=(j%2?std::sin(angle):std::cos(angle))*(j<2?1.:normalized);
        }
        for(unsigned pass=0;pass<2;++pass)
            for(unsigned k=0;k<j;++k) {
                const auto against=dot(row,basis[k]);
                for(unsigned i=0;i<samples;++i) row[i]-=against*basis[k][i];
            }
        const auto norm=std::sqrt(dot(row,row));
        for(auto& x:row) x/=norm;
    }
    return basis;
}

double greatest_eigenvalue(Small matrix,unsigned n) {
    for(unsigned sweep=0;sweep<12;++sweep)
        for(unsigned p=0;p<n;++p)
            for(unsigned q=p+1;q<n;++q) {
                if(std::abs(matrix[p][q])<1e-16) continue;
                const auto angle=.5*std::atan2(2.*matrix[p][q],matrix[q][q]-matrix[p][p]);
                const auto c=std::cos(angle),s=std::sin(angle);
                const auto pp=matrix[p][p],pq=matrix[p][q],qq=matrix[q][q];
                matrix[p][p]=c*c*pp-2*c*s*pq+s*s*qq;
                matrix[q][q]=s*s*pp+2*c*s*pq+c*c*qq;
                matrix[p][q]=matrix[q][p]=0.;
                for(unsigned k=0;k<n;++k) {
                    if(k==p||k==q) continue;
                    const auto kp=matrix[k][p],kq=matrix[k][q];
                    matrix[k][p]=matrix[p][k]=c*kp-s*kq;
                    matrix[k][q]=matrix[q][k]=s*kp+c*kq;
                }
            }
    double largest=matrix[0][0];
    for(unsigned k=1;k<n;++k) largest=std::max(largest,matrix[k][k]);
    return largest;
}

double principal_sine(const Space& a,const Space& b,unsigned rank) {
    Small cross{},gram{};
    for(unsigned i=0;i<rank;++i)
        for(unsigned j=0;j<rank;++j)
            cross[i][j]=dot(a[i],b[j]);
    for(unsigned i=0;i<rank;++i)
        for(unsigned j=0;j<rank;++j)
            for(unsigned k=0;k<rank;++k)
                gram[i][j]+=cross[i][k]*cross[j][k];
    return std::sqrt(std::max(0.,1.-greatest_eigenvalue(gram,rank)));
}

Space after_reservation(Space tone_space,const Space& reserved,unsigned rank) {
    for(unsigned j=0;j<rank;++j) {
        auto& row=tone_space[j];
        for(unsigned pass=0;pass<2;++pass) {
            for(unsigned k=0;k<rank;++k) {
                const auto a=dot(row,reserved[k]);
                for(unsigned i=0;i<row.size();++i) row[i]-=a*reserved[k][i];
            }
            for(unsigned k=0;k<j;++k) {
                const auto a=dot(row,tone_space[k]);
                for(unsigned i=0;i<row.size();++i) row[i]-=a*tone_space[k][i];
            }
        }
        const auto norm=std::sqrt(dot(row,row));
        for(auto& x:row) x/=norm;
    }
    return tone_space;
}

// Separation of an allowed tone from a rival with the reserved tone also
// fitted. The reference and held bases are mutually orthogonal.
double after_rival(const Space& legal,const Space& reserved,const Space& rival,unsigned rank) {
    const auto held=after_reservation(rival,reserved,rank);
    Small gram{};
    for(unsigned i=0;i<rank;++i)
        for(unsigned j=0;j<rank;++j)
            for(unsigned k=0;k<rank;++k)
                gram[i][j]+=dot(legal[i],reserved[k])*dot(legal[j],reserved[k])+
                    dot(legal[i],held[k])*dot(legal[j],held[k]);
    return std::sqrt(std::max(0.,1.-greatest_eigenvalue(gram,rank)));
}

void show_shift_conflicts(const std::array<unsigned,16>& word) {
    std::cout<<"reserved_word=";
    for(const auto value:word) std::cout<<value;
    std::cout<<" cyclic_lag_conflicts=";
    for(unsigned lag=1;lag<word.size();++lag) {
        unsigned conflicts=0;
        for(unsigned j=0;j<word.size();++j) conflicts+=word[j]==word[(j+lag)%word.size()];
        std::cout<<(lag==1?"":",")<<conflicts;
    }
    std::cout<<'\n';
}

int main() {
    std::cout<<std::setprecision(10);
    for(unsigned n:{576,720,891,934,1377})
        for(unsigned rank:{2,4}) {
            std::array<Space,4> all;
            for(unsigned k=0;k<all.size();++k) all[k]=tone(k,n,rank);
            std::array<double,3> minimum;
            minimum.fill(1.);
            for(unsigned i=0;i<all.size();++i)
                for(unsigned j=i+1;j<all.size();++j)
                    minimum[j-i-1]=std::min(minimum[j-i-1],principal_sine(all[i],all[j],rank));
            double three_choices=1.,two_choices=1.;
            for(unsigned r=0;r<all.size();++r)
                for(unsigned i=0;i<all.size();++i)
                    for(unsigned j=0;j<all.size();++j) {
                        if(i==r||j==r||i==j) continue;
                        const auto margin=after_rival(all[i],all[r],all[j],rank);
                        three_choices=std::min(three_choices,margin);
                        if((r==0&&i>=2&&j>=2)||(r==3&&i<=1&&j<=1))
                            two_choices=std::min(two_choices,margin);
                    }
            std::cout<<"ticks="<<n<<" rank="<<rank<<" minimum_sine="<<minimum[0]<<","
                     <<minimum[1]<<","<<minimum[2]<<" allowed_vs_reserved_and_rival_sine="
                     <<three_choices<<","<<two_choices<<'\n';
        }
    unsigned codewords=0;
    for(unsigned a=0;a<4;++a)
        for(unsigned b=0;b<4;++b)
            codewords+=a>=2||b<=1;
    std::cout<<"Q4_pair_codewords="<<codewords<<" bits_per_symbol="<<std::log2(codewords)/2.<<"\n";
    show_shift_conflicts({1,1,2,3,0,1,0,3,2,3,2,2,3,1,0,0});
    show_shift_conflicts({3,0,3,3,0,3,0,3,0,3,3,0,0,0,0,3});
}
