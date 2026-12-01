// During conversion only. Each TIM associates an indexed image rectangle with
// a CLUT. Different roadside tiles can occupy the same VRAM address on the two
// pages. Test the triangle's actual atlas footprint before using route position.
struct ImageRect {
    unsigned x,y,w,h,clut;
};
using TexturePages = std::array<std::vector<ImageRect>,2>;
static TexturePages readTexturePages(const Bytes &bytes) {
    auto u16=[&](size_t pos)->unsigned {
        require(pos<=bytes.size() && bytes.size()-pos>=2,"Truncated texture bank");
        return bytes[pos]|(unsigned(bytes[pos+1])<<8);
    };
    auto u32=[&](size_t pos){return u16(pos)|(u16(pos+2)<<16);};
    TexturePages pages;
    for(int page=0;page<2;page++) {
        int block=page?3:4;
        size_t cursor=u32(block*4)+4ull, end=page?u32(16):bytes.size();
        require(cursor<=end && end<=bytes.size(),"Invalid texture chain");
        while(end-cursor>=4) {
            unsigned length=u32(cursor);cursor+=4;
            if(!length || length>0x7fffffffu)break;
            require(length>=8 && length<=end-cursor,"Invalid texture entry");
            size_t at=cursor+8;
            bool hasPalette=(u32(cursor+4)&8)!=0;
            unsigned clut=UINT32_MAX;
            for(int part=0;part<(hasPalette?2:1);part++) {
                require(cursor+length-at>=12,"Truncated TIM");
                unsigned size=u32(at),x=u16(at+4),y=u16(at+6),w=u16(at+8),h=u16(at+10);
                require(size>=12 && size<=cursor+length-at,"Invalid TIM rectangle");
                if(hasPalette && part==0)clut=(y<<6)|(x>>4);
                else if(w && h)pages[page].push_back({x,y,w,h,clut});
                at+=size;
            }
            cursor+=length;
        }
    }
    return pages;
}
static int pageVote(const TexturePages &pages,const std::array<int,6> &key,float u,float v) {
    const unsigned page=key[0], mode=(page>>7)&3;
    unsigned x=static_cast<unsigned>(std::floor((u-std::floor(u))*256))&255;
    unsigned y=static_cast<unsigned>(std::floor((v-std::floor(v))*256))&255;
    if(key[2] && key[3]) {x=x%key[2]+key[4];y=y%key[3]+key[5];}
    x=(page&15)*64+(mode==0?x/4:mode==1?x/2:x);
    y+=((page>>4)&1)*256;
    bool match[2]={};
    for(unsigned bank=0;bank<2;bank++){
        // Last upload wins for overlapping TIM rectangles.
        for(auto it=pages[bank].rbegin();it!=pages[bank].rend();++it){
            if(x<it->x||x>=it->x+it->w||y<it->y||y>=it->y+it->h)continue;
            match[bank]=it->clut==static_cast<unsigned>(key[1]);
            break;
        }
    }
    return int(match[1])-int(match[0]);
}
