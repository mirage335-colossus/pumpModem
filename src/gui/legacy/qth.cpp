#include "qth.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <vector>

namespace datapump::gui::legacy_ui {
namespace {
bool letter(char c) {return c>='A'&&c<='Z';}
bool digit(char c) {return c>='0'&&c<='9';}
char upper(char c) {return c>='a'&&c<='z'?static_cast<char>(c-'a'+'A'):c;}
bool call(std::string_view s) {
    if(s.size()<3||s.size()>15||s.front()=='/'||s.back()=='/')return false;
    bool has_digit=false,call_component=false;
    char previous=0;
    for(char c:s) {
        if(letter(c)) {
            if(has_digit)call_component=true;
        }
        else if(digit(c))has_digit=true;
        else if(c!='/'||previous=='/')return false;
        else has_digit=false;
        previous=c;
    }
    // Grid locators and numeric reports must not be mistaken for callsigns.
    return call_component;
}
std::optional<Qth> grid(std::string_view s) {
    if(s=="RR73"||(s.size()!=4&&s.size()!=6&&s.size()!=8&&s.size()!=10))return {};
    if(s[0]<'A'||s[0]>'R'||s[1]<'A'||s[1]>'R'||!digit(s[2])||!digit(s[3]))return {};
    double lon=-180+20*(s[0]-'A')+2*(s[2]-'0');
    double lat=-90+10*(s[1]-'A')+(s[3]-'0');
    double dx=2,dy=1;
    if(s.size()>=6) {
        if(s[4]<'A'||s[4]>'X'||s[5]<'A'||s[5]>'X')return {};
        dx/=24;dy/=24;lon+=dx*(s[4]-'A');lat+=dy*(s[5]-'A');
    }
    if(s.size()>=8) {
        if(!digit(s[6])||!digit(s[7]))return {};
        dx/=10;dy/=10;lon+=dx*(s[6]-'0');lat+=dy*(s[7]-'0');
    }
    if(s.size()==10) {
        if(s[8]<'A'||s[8]>'X'||s[9]<'A'||s[9]>'X')return {};
        dx/=24;dy/=24;lon+=dx*(s[8]-'A');lat+=dy*(s[9]-'A');
    }
    return Qth{lat+dy/2,lon+dx/2,std::string(s),{}};
}
bool modifier(std::string_view s) {
    // CQ modifiers are short alphabetic or three-digit calling directions.
    return (s.size()==3&&std::all_of(s.begin(),s.end(),digit))||
        (s.size()>=1&&s.size()<=4&&std::all_of(s.begin(),s.end(),letter));
}
std::optional<Qth> ft(const std::vector<std::string_view>& t) {
    if(t.size()<3||t.size()>5)return {};
    std::size_t sender=1;
    if(t[0]=="CQ"||t[0]=="QRZ"||t[0]=="DE") {
        if(!call(t[1])) {
            if(t[0]!="CQ"||t.size()!=4||!modifier(t[1]))return {};
            sender=2;
        }
    } else if(!call(t[0])||!call(t[1]))return {};
    if(!call(t[sender]))return {};
    std::size_t loc=sender+1;
    if(loc<t.size()&&t[loc]=="R")++loc;
    if(loc+1!=t.size())return {};
    // Standard FT messages carry four-character grids.
    if(t[loc].size()!=4)return {};
    auto result=grid(t[loc]);
    if(result)result->callsign=t[sender];
    return result;
}
std::optional<double> number(std::string_view s) {
    if(s.empty()||s.size()>16)return {};
    if(s.front()=='+')s.remove_prefix(1);
    if(s.empty())return {};
    double value=0;
    const auto [end,ec]=std::from_chars(s.data(),s.data()+s.size(),value,std::chars_format::fixed);
    if(ec!=std::errc{}||end!=s.data()+s.size()||!std::isfinite(value))return {};
    return value;
}
struct Coordinate {double value;char direction;};
std::optional<Coordinate> coordinate(std::string_view s) {
    if(s.empty())return {};
    char direction=0;
    if(s.back()=='N'||s.back()=='S'||s.back()=='E'||s.back()=='W') {
        direction=s.back();s.remove_suffix(1);
    }
    auto value=number(s);
    if(!value|| (direction&&*value<0))return {};
    if(direction=='S'||direction=='W')*value=-*value;
    return Coordinate{*value,direction};
}
std::optional<Qth> coordinates(std::string_view a,std::string_view b) {
    auto x=coordinate(a),y=coordinate(b);
    if(!x||!y)return {};
    auto latitude=[](char c){return c=='N'||c=='S';};
    auto longitude=[](char c){return c=='E'||c=='W';};
    if(longitude(x->direction)&&latitude(y->direction))std::swap(x,y);
    if((x->direction&&!latitude(x->direction))||(y->direction&&!longitude(y->direction))||
        std::abs(x->value)>90||std::abs(y->value)>180)return {};
    return Qth{x->value,y->value,{},{}};
}
bool label(std::string_view s) {
    return s=="QTH"||s=="LOC"||s=="LOCATOR"||s=="GRID"||s=="MAIDENHEAD";
}
}
std::optional<Qth> parse_qth(legacy::Mode mode,std::string_view line) {
    if(line.empty()||line.size()>256)return {};
    // Keep only ASCII words, signed decimal values and separators. Other
    // printable characters in conversation remain part of their token so
    // they cannot manufacture a marker or a valid locator prefix.
    std::string normalized;
    normalized.reserve(line.size());
    while(!line.empty()&&(line.back()==' '||line.back()=='\t'))line.remove_suffix(1);
    if(!line.empty()&&line.back()=='.')line.remove_suffix(1);
    for(std::size_t i=0;i<line.size();++i) {
        char c=line[i];
        c=upper(c);
        // Sentence punctuation may follow a complete token in ordinary
        // conversation. Keep periods inside numbers and words intact.
        if(!legacy::is_ft(mode)&&(c=='.'||c=='!'||c=='?'||c==';')) {
            auto end=i+1;
            while(end<line.size()&&(line[end]=='.'||line[end]=='!'||line[end]=='?'||line[end]==';'))++end;
            if(end==line.size()||line[end]==' '||line[end]=='\t') {
                normalized+=' ';i=end-1;continue;
            }
        }
        if(letter(c)||digit(c)||c=='+'||c=='-'||c=='.'||c=='/')normalized+=c;
        else if(c==' '||c=='\t'||c==':'||c=='='||c==',')normalized+=' ';
        else if(!legacy::is_ft(mode)&&static_cast<unsigned char>(c)>=32&&c!=127)normalized+='#';
        else return {};
    }
    std::vector<std::string_view> tokens;
    for(std::size_t i=0;i<normalized.size();) {
        if(normalized[i]==' ') {++i;continue;}
        auto end=normalized.find(' ',i);
        if(end==std::string::npos)end=normalized.size();
        tokens.emplace_back(normalized.data()+i,end-i);i=end;
    }
    if(legacy::is_ft(mode))return ft(tokens);
    if(mode!=legacy::Mode::bpsk31&&mode!=legacy::Mode::bpsk63&&mode!=legacy::Mode::bpsk125&&
       mode!=legacy::Mode::olivia4_2000&&mode!=legacy::Mode::morse&&
       mode!=legacy::Mode::qpsk31)return {};
    std::string sender;
    for(std::size_t marker=0;marker<tokens.size();++marker) {
        if(!label(tokens[marker]))continue;
        auto start=marker+1;
        if(start<tokens.size()&&(tokens[start]=="IS"||tokens[start]=="AT"))++start;
        if(start<tokens.size()&&label(tokens[start]))++start;
        if(start>=tokens.size())continue;
        // Consume whole tokens only. A prefix of a malformed locator is
        // never a location, even when more conversation follows it.
        auto result=grid(tokens[start]);
        if(!result&&start+1<tokens.size())result=coordinates(tokens[start],tokens[start+1]);
        if(!result&&start+3<tokens.size()&&tokens[start+1].size()==1&&tokens[start+3].size()==1) {
            const auto a=std::string(tokens[start])+std::string(tokens[start+1]);
            const auto b=std::string(tokens[start+2])+std::string(tokens[start+3]);
            result=coordinates(a,b);
        }
        if(!result)continue;
        for(std::size_t i=marker;i>=2;--i) {
            if(tokens[i-2]=="DE"&&call(tokens[i-1])) {sender=tokens[i-1];break;}
        }
        if(sender.empty()&&marker==1&&call(tokens[0]))sender=tokens[0];
        result->callsign=std::move(sender);
        return result;
    }
    return {};
}
}
