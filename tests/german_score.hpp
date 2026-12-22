#pragma once
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <numeric>
#include <sstream>
#include <string>
#include <vector>

namespace synthetic {
// Scoring only. Neither reference text nor normalized tokens are passed to
// the recognizer. Keep compounds, umlauts, names and negations significant.
using Words=std::vector<std::string>;
inline Words words(std::string text) {
    for(char& c:text) {
        if(c>='A' && c<='Z') c+='a'-'A';
        if(c=='.' || c==',' || c=='!' || c=='?' || c==':' || c==';') c=' ';
    }
    for(size_t i=0;i+1<text.size();++i) if(uint8_t(text[i])==0xc3) {
        auto b=uint8_t(text[i+1]);
        if(b==0x84 || b==0x96 || b==0x9c) text[i+1]=char(b+32);
    }
    std::istringstream input(text);
    Words out;
    for(std::string token;input>>token;) out.push_back(token);
    return out;
}

inline size_t edits(const Words& reference,const Words& decoded) {
    std::vector<size_t> row(decoded.size()+1);
    std::iota(row.begin(),row.end(),size_t(0));
    for(auto& word:reference) {
        size_t diagonal=row[0]++;
        for(size_t j=1;j<row.size();++j) {
            auto old=row[j];
            row[j]=std::min({old+1,row[j-1]+1,diagonal+(word!=decoded[j-1])});
            diagonal=old;
        }
    }
    return row.back();
}

struct GermanScore {
    size_t errors=0,total=0,exact=0,clips=0;
    unsigned elapsed=0;
    void add(const std::string& reference,const std::string& decoded,unsigned duration) {
        auto target=words(reference);
        auto n=edits(target,words(decoded));
        errors+=n;
        total+=target.size();
        exact+=n==0;
        ++clips;
        elapsed+=duration;
    }
    void report(const char* label) const {
        assert(total && clips);
        std::printf("%s: %zu/%zu word edits (%.1f%% WER), %zu/%zu exact, %zu ms/clip\n",
                    label,errors,total,100.0*errors/total,exact,clips,size_t(elapsed/clips));
    }
};
}
