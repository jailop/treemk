#include "ui/editor/TextBuffer.hpp"
#include <random>
#include <string>
#include <cstdio>
using namespace treemk::ui;
static std::vector<std::size_t> naiveStarts(const std::string& t){
    std::vector<std::size_t> s{0};
    for(size_t i=0;i<t.size();++i) if(t[i]=='\n') s.push_back(i+1);
    return s;
}
int main(){
    TextBuffer b; std::mt19937 rng(20261130);
    const std::string alpha="ab c\n\nde";
    std::string text="seed\ntext"; b.setText(text);
    std::vector<std::string> log;
    for(int i=0;i<500000;++i){
        size_t pos=std::uniform_int_distribution<size_t>(0,text.size())(rng);
        int op=std::uniform_int_distribution<int>(0,2)(rng);
        char buf[128];
        if(op==0||(op==1&&text.empty())){
            std::string chunk; int len=std::uniform_int_distribution<int>(0,4)(rng);
            for(int k=0;k<len;++k) chunk+=alpha[std::uniform_int_distribution<int>(1,7)(rng)];
            snprintf(buf,sizeof buf,"insert %zu '%s'",pos,chunk.c_str());
            b.insert(pos,chunk); text.insert(pos,chunk);
        } else if(op==1){
            size_t len=std::min((size_t)std::uniform_int_distribution<int>(0,5)(rng),text.size()-pos);
            snprintf(buf,sizeof buf,"remove %zu %zu",pos,len);
            b.remove(pos,len); text.erase(pos,len);
        } else {
            char c=alpha[std::uniform_int_distribution<int>(1,7)(rng)];
            uint64_t tk=std::uniform_int_distribution<int>(0,3)(rng);
            snprintf(buf,sizeof buf,"typed %zu '%c' tok%llu",pos,c,(unsigned long long)tk);
            b.insertTyped(pos,c,tk); text.insert(pos,1,c);
        }
        log.push_back(buf);
        if(b.text()!=text){printf("TEXT DIVERGE %d (%s)\n",i,buf);break;}
        if(b.lineStarts()!=naiveStarts(text)){
            printf("INDEX DIVERGE op %d (%s)\n",i,buf);
            printf("  text=\"%s\"\n  got:",text.c_str());
            for(auto v:b.lineStarts())printf("%zu ",v);
            printf("\n  naive:"); for(auto v:naiveStarts(text))printf("%zu ",v); printf("\n  history:\n");
            for(size_t k=i>=8?i-8:0;k<log.size();++k)printf("    [%zu] %s\n",k,log[k].c_str());
            return 1;
        }
    }
    printf("no divergence\n"); return 0;
}
