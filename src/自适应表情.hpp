// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "面板方案.hpp"
#include <numeric>
#include <type_traits>

// Geometry is in MOD3 local space (+Y up, +Z towards the viewer). All tolerances
// use the measured excursion, so fitting needs neither a model ID nor a scale table.
namespace sks::fit {
using Index=uint32_t;
using Points=std::vector<Vec3>;
struct Pair {Index top,bottom;float travel;};
struct Surface {
    std::vector<Index> samples;
    std::vector<std::array<Index,3>> faces;
    std::vector<Index> vertices; // all inputs, including the lip seam
};
enum Group {None,EyeL,EyeR,Shared,Seal,BrowL,BrowR,Groups};
struct Binding {
    Index key;
    Group group;
    bool layer{};
    bool operator==(const Binding&)const=default;
};
struct Layout {
    std::vector<Binding> driven;
    Index jaw{},brows[2]{};
    bool operator==(const Layout&)const=default;
};
inline Layout identify(const Mesh& m,const RowSettings& row,const Control& config){
    Layout found;
    float best[3]{};
    bool authoredBlink=false;
    // Ask the actual bindings. A compound lid formula already subtracts the
    // detail shapes. Its residual, never the original blink, is our input.
    for(Index i=1;i<m.keys.size();i++){
        auto& k=m.keys[i];
        // Avatar Blink Fix exports an empty separator, often after the eye keys.
        // Respect that mesh's authored stroke without disabling facial contacts.
        if(k.name=="---Avatar Blink Fix---"&&linked::noDelta(m,i))authoredBlink=true;
        auto it=row.bindings.find(k.name);
        if(it==row.bindings.end()||it->second<0||row.suppressed.contains(k.name)||k.parent==i||linked::noDelta(m,i))continue;
        int ch=it->second;
        auto responds=[&](int axis,int gate=-1){
            if(ch<catalog::ruleBase)return ch==axis?1.f:0.f;
            if(size_t(ch-catalog::ruleBase)>=std::size(catalog::rules))return 0.f;
            int f=catalog::rules[ch-catalog::ruleBase].formula;
            FaceValues v{};float baseline=0;
            if(gate>=0){v[gate]=1;baseline=catalog::formulaValue(f,v);}
            v[axis]=1;
            return std::max(0.f,catalog::formulaValue(f,v)-baseline);
        };
        auto seed=[&](Index& dst,int j,float value){
            if(value>best[j]&&!k.rows.empty()){best[j]=value;dst=i;}
        };
        seed(found.jaw,0,std::max(responds(A),responds(Open)));
        const bool left=responds(BlinkL)||responds(ShutL),right=responds(BlinkR)||responds(ShutR);
        Group group=None;bool layer=false;
        if(left||right)group=left&&right?Shared:left?EyeL:EyeR;
        else if(responds(PressL)||responds(PressR)||responds(RollTopL)||responds(RollTopR)||
                responds(RollBottomL)||responds(RollBottomR)||responds(ChinUp))group=Seal;
        else{
            // Probe gated layers as well as direct channels. A smile alone
            // must never turn a mouth binding into an eyelid candidate.
            auto detail=[&](int s){
                return responds(JoyL+s)||responds(HalfL+s)||responds(SquintL+s)||
                    responds(CheekLiftL+s)||responds(LidLiftL+s)||
                    responds(JoyL+s,BlinkL+s)||responds(LidLiftL+s,SmileL+s);
            };
            bool l=detail(0),r=detail(1);
            if(l||r){group=l&&r?Shared:l?EyeL:EyeR;layer=true;}
            for(int s=0;s<2;s++){
                float down=responds(BrowDownL+s);
                seed(found.brows[s],1+s,down);
                if(down||responds(BringL+s)){group=s?BrowR:BrowL;layer=false;}
            }
        }
        if(group==None||std::any_of(config.signals.begin(),config.signals.end(),[&](auto& b){
            return b.name==k.name||int(b.channel)==ch;
        }))continue;
        found.driven.push_back({i,group,layer});
    }
    if(authoredBlink)std::erase_if(found.driven,[](Binding b){return b.group<=Shared;});
    return found;
}
inline float dist2(float x,float y){return x*x+y*y;}
inline void add(Vec3& a,const Vec3& b,float weight){
    for(int j=0;j<3;++j)a[j]+=b[j]*weight;
}
inline bool valid(Vec3 p){
    for(float x:p)if(!std::isfinite(x)||std::abs(x)>1.e5f)return false;
    return true;
}
struct Motion {Index vertex;Vec3 offset;};
struct Term {
    Index key;Group group;std::vector<Motion> moves;
    float layerStroke{},rightStroke{}; // second stroke only for a detail shared by two independent lids
    float stroke(Group eye)const{
        if(rightStroke&&eye==EyeR)return rightStroke;
        return layerStroke?layerStroke:1.f;
    }
};
struct Plan {
    std::array<std::vector<Pair>,3> lids;
    std::vector<Pair> seam;
    std::array<Surface,3> surface; // teeth and the two brows
    Points rest;
    std::vector<Term> terms;
    float unit{};
};
struct Builder {
    const Mesh& mesh;
    Points base;
    // Compare every geometry input used below, after matching Layout. Slider
    // defaults, limits and mute flags are read from each owner's mesh by State.
    // Draw attributes after XYZ (normals, UVs, etc.) never enter the plan.
    static bool sameGeometry(const Mesh& a,const Mesh& b){
        if(a.count!=b.count||a.relative!=b.relative||a.keys.size()!=b.keys.size()||
           a.masks.size()!=b.masks.size()||a.triangles!=b.triangles)return false;
        for(size_t i=0;i<a.count;i++)
            if(memcmp(a.neutral.data()+i*a.stride,b.neutral.data()+i*b.stride,12))return false;
        static_assert(std::is_trivially_copyable_v<Delta> && sizeof(Delta)==sizeof(uint32_t)+3*sizeof(float));
        auto sameBytes=[]<class T>(const std::vector<T>& x,const std::vector<T>& y){
            return x.size()==y.size()&&(x.empty()||!memcmp(x.data(),y.data(),x.size()*sizeof(T)));
        };
        for(size_t i=0;i<a.masks.size();i++)if(!sameBytes(a.masks[i],b.masks[i]))return false;
        for(size_t i=0;i<a.keys.size();i++){
            auto& x=a.keys[i];auto& y=b.keys[i];
            if(x.name!=y.name||x.parent!=y.parent||x.mask!=y.mask||!sameBytes(x.rows,y.rows))return false;
        }
        return true;
    }
    explicit Builder(const Mesh& m):mesh(m),base(m.count){
        for(Index i=0;i<m.count;i++)memcpy(base[i].data(),m.neutral.data()+size_t(i)*m.stride,12);
    }
    // MHWKEYS stores basis-relative deltas. Both operands use the child's mask.
    template<class F>void offsets(Index id,F emit)const{
        auto& k=mesh.keys[id];auto& a=k.rows;auto& b=mesh.keys[k.parent].rows;
        size_t i=0,j=0;
        while(i<a.size()||j<b.size()){
            auto v=std::min(i<a.size()?a[i].index:UINT_MAX,j<b.size()?b[j].index:UINT_MAX);
            Vec3 x{};
            if(i<a.size()&&a[i].index==v)x=a[i++].v;
            if(j<b.size()&&b[j].index==v)add(x,b[j++].v,-1);
            if(k.mask>=0)for(float& f:x)f*=mesh.masks[k.mask][v];
            emit(v,x);
        }
    }
    Points motion(Index id)const{
        Points out(mesh.count);offsets(id,[&](Index v,Vec3 d){out[v]=d;});return out;
    }
    // One representative per strip, chosen at the authored closed pose.
    // Match both directions of travel. A nearly stationary lower lid is
    // allowed only when several strips corroborate the same closing edge.
    std::vector<Pair> eyelid(Index id)const{
        auto d=motion(id);float peak=0;
        for(auto v:d){if(!valid(v))return {};peak=std::max(peak,-v[1]);}
        if(peak<1.e-5f)return {};
        std::vector<Index> high,low;
        Points end=base;
        for(Index i=0;i<mesh.count;i++){
            add(end[i],d[i],1);
            if(d[i][1]<-.52f*peak)high.push_back(i);
            if(d[i][1]>.012f*peak)low.push_back(i);
        }
        if(high.size()<6||low.size()<5||high.size()*low.size()>2000000)return {};
        std::sort(high.begin(),high.end(),[&](auto a,auto b){return end[a][0]<end[b][0];});
        size_t edge=high.size()/24;
        float x=end[high[edge]][0],width=end[high[high.size()-1-edge]][0]-x;
        if(width<peak*.4f||width>peak*16)return {};
        constexpr int n=16;
        Pair pairs[n]{};float scores[n]{};
        for(auto a:high){
            float t=(end[a][0]-x)/width;
            if(t<0||t>1)continue;
            int bin=std::min(n-1,int(t*n));
            for(auto b:low){
                float travel=d[b][1]-d[a][1];
                float gap=(end[a][1]-end[b][1])/travel;
                if(gap<-.008f||gap>.25f)continue;
                float r=dist2(end[a][0]-end[b][0],end[a][2]-end[b][2])/(travel*travel);
                float score=r+.35f*dist2(gap-.035f,0);
                if(score>.0324f||(pairs[bin].travel&&scores[bin]<=score))continue;
                scores[bin]=score;pairs[bin]={a,b,travel};
            }
        }
        std::vector<Pair> result;
        for(auto p:pairs)if(p.travel)result.push_back(p);
        if(result.size()<5||end[result.back().top][0]-end[result.front().top][0]<.32f*width)return {};
        return result;
    }
    // Find a single connected skin patch whose two margins separate on opening.
    // This excludes the tongue and the two detached dental arches.
    void contacts(Plan& plan,const Layout& layout)const{
        auto& indices=mesh.triangles;
        if(!layout.jaw||indices.empty()||indices.size()%3)return;
        auto d=motion(layout.jaw);
        std::vector<Index> component(mesh.count);
        std::iota(component.begin(),component.end(),0u);
        auto root=[&](Index i){
            while(component[i]!=i){component[i]=component[component[i]];i=component[i];}
            return i;
        };
        for(size_t i=0;i<indices.size();i+=3){
            Index a=root(indices[i]);
            for(int c=1;c<3;c++)component[root(indices[i+c])]=a;
        }
        float up=0,down=0;
        for(auto v:d){if(!valid(v))return;up=std::max(up,v[1]);down=std::max(down,-v[1]);}
        if(std::min(up,down)<1.e-5f)return;
        std::vector<std::array<int,2>> counts(mesh.count);
        for(Index i=0;i<mesh.count;i++){
            auto& c=counts[component[i]=root(i)];
            c[0]+=d[i][1]>.22f*up;c[1]+=d[i][1]<-.22f*down;
        }
        Index skin=0;int support=0;
        for(Index i=0;i<mesh.count;i++){
            int n=std::min(counts[i][0],counts[i][1]);
            if(n>support){support=n;skin=i;}
        }
        if(support<6)return;
        std::vector<Index> hi,lo;
        for(Index i=0;i<mesh.count;i++)if(component[i]==skin){
            if(d[i][1]>.22f*up)hi.push_back(i);
            if(d[i][1]<-.22f*down)lo.push_back(i);
        }
        if(hi.size()*lo.size()>2000000)return;
        std::vector<Pair> candidates;
        float left=FLT_MAX,right=-FLT_MAX;
        for(auto a:hi){
            float best=.012f;Pair picked{};
            for(auto b:lo){
                float travel=d[a][1]-d[b][1],gap=base[a][1]-base[b][1];
                if(gap<-.03f*travel||gap>.09f*travel)continue;
                float score=(dist2(base[a][0]-base[b][0],base[a][2]-base[b][2])+gap*gap)/(travel*travel);
                if(score<best){best=score;picked={a,b,travel};}
            }
            if(!picked.travel)continue;
            candidates.push_back(picked);
            left=std::min(left,base[a][0]);right=std::max(right,base[a][0]);
        }
        if(right-left<up*.8f||candidates.size()<5)return;
        Pair strip[15]{};
        for(auto p:candidates){
            auto& front=strip[std::clamp(int(14*(base[p.top][0]-left)/(right-left)+.5f),0,14)];
            if(!front.travel||base[front.top][2]<base[p.top][2])front=p;
        }
        for(auto p:strip)if(p.travel){
            plan.seam.push_back(p);plan.unit=std::max(plan.unit,p.travel);
        }
        if(plan.seam.size()<5){plan.seam.clear();return;}
        // Locate independent moving geometry by its displacement, never by
        // material name. Markers are read only, even if they are muted.
        auto probes=[&](int region,Index id,int arch){
            if(!id)return;
            auto transform=motion(id);
            std::vector<Index> pool;
            float x0=FLT_MAX,x1=-FLT_MAX,y0=FLT_MAX,y1=-FLT_MAX,z=-FLT_MAX;
            for(Index i=0;i<mesh.count;i++){
                auto v=transform[i];if(!valid(v))return;
                if(component[i]==skin||morph::dot(v,v)<.0001f*plan.unit*plan.unit)continue;
                if(region&&v[1]>=-.01f*plan.unit)continue;
                if(arch&&d[i][1]*arch<=.01f*plan.unit)continue;
                auto [x,y,depth]=base[i];pool.push_back(i);
                x0=std::min(x0,x);x1=std::max(x1,x);y0=std::min(y0,y);y1=std::max(y1,y);z=std::max(z,depth);
            }
            if(pool.size()<5||pool.size()>4096||x1-x0<.12f*plan.unit||x1-x0>12*plan.unit)return;
            const int columns=region?16:8,rows=region?3:2;
            int chosen[48];std::fill_n(chosen,48,-1);
            for(auto i:pool){
                auto [x,y,depth]=base[i];
                if(!region&&depth<z-.18f*(x1-x0))continue;
                int col=std::clamp(int(columns*(x-x0)/(x1-x0)),0,columns-1);
                int row=y1>y0?std::clamp(int(rows*(y-y0)/(y1-y0)),0,rows-1):0;
                int& best=chosen[col+row*columns];
                if(best<0||(region?y<base[best][1]:depth>base[best][2]))best=int(i);
            }
            auto& s=plan.surface[region];
            for(int i:chosen)if(i>=0)s.samples.push_back(Index(i));
        };
        Index upper=0,lower=0,width=0;
        for(Index i=1;i<mesh.keys.size();i++){
            auto& name=mesh.keys[i].name;
            auto key=catalog::fold(std::string_view(name).substr(name.rfind('.')+1));
            if(key==L"toothtoppositionup"||key==L"toothupperback"||key.starts_with(L"toothuppermoveback"))upper=i;
            if(key==L"toothunderpositiondown"||key==L"toothlowerback"||key.starts_with(L"toothundermoveback"))lower=i;
            if(key==L"toothnarrow")width=i;
        }
        probes(0,upper?upper:width,upper?0:1);probes(0,lower?lower:width,lower?0:-1);
        for(int s=0;s<2;s++)probes(1+s,layout.brows[s],0);
        for(auto& s:plan.surface){
            if(s.samples.size()<3){s={};continue;}
            Vec3 a=base[s.samples[0]],b=a;
            for(auto v:s.samples)for(int k=0;k<3;k++){a[k]=std::min(a[k],base[v][k]);b[k]=std::max(b[k],base[v][k]);}
            const float pad=plan.unit*1.15f;
            for(size_t j=0;j<indices.size();j+=3){
                if(component[indices[j]]!=skin)continue;
                std::array<Index,3> face={indices[j],indices[j+1],indices[j+2]};
                auto inBounds=[&](Index v){
                    auto& p=base[v];return p[0]>=a[0]-pad&&p[0]<=b[0]+pad&&p[1]>=a[1]-pad&&p[1]<=b[1]+pad&&p[2]>=a[2]-pad;
                };
                if(std::any_of(face.begin(),face.end(),inBounds))s.faces.push_back(face);
            }
            if(s.faces.empty()||s.faces.size()>2400)s={};
        }
    }
    Plan build(const Layout& layout)const{
        Plan p;
        if(!std::all_of(base.begin(),base.end(),valid)||mesh.keys.size()>4096)return {};
        size_t work=0;
        for(auto& k:mesh.keys)if((work+=k.rows.size()+mesh.keys[k.parent].rows.size())>5000000)return {};
        int count[Groups]{};
        for(auto b:layout.driven)if(!b.layer)count[b.group]++;
        for(auto [id,g,layer]:layout.driven)if(!layer&&g>=EyeL&&g<=Shared&&count[g]==1){
            if(g==Shared&&(count[EyeL]||count[EyeR]))continue;
            p.lids[g-EyeL]=eyelid(id);
        }
        if(count[Seal]||count[BrowL]||count[BrowR])contacts(p,layout);
        // Retain just the points referenced by an accepted test. No model or
        // graphics pointers are kept in the solver.
        std::vector<Index> map(mesh.count,UINT_MAX);
        auto pack=[&](Index& id){
            if(map[id]==UINT_MAX){map[id]=Index(p.rest.size());p.rest.push_back(base[id]);}
            id=map[id];
        };
        auto packPairs=[&](auto& list){for(auto& pair:list){pack(pair.top);pack(pair.bottom);}};
        for(auto& list:p.lids)packPairs(list);
        packPairs(p.seam);
        for(auto& s:p.surface){
            for(auto& v:s.samples)pack(v);
            for(auto& tri:s.faces)for(auto& v:tri)pack(v);
        }
        if(p.rest.empty()||p.rest.size()>6000)return {};
        for(size_t r=0;r<p.surface.size();r++){
            auto& s=p.surface[r];
            std::vector<bool> used(p.rest.size());
            if(!r)for(auto pair:p.seam)used[pair.top]=used[pair.bottom]=true;
            for(auto id:s.samples)used[id]=true;
            for(auto face:s.faces)for(auto id:face)used[id]=true;
            for(Index id=0;id<used.size();id++)if(used[id])s.vertices.push_back(id);
        }
        size_t moves=0;
        std::vector<float> y(p.rest.size());
        for(Index i=1;i<mesh.keys.size();i++){
            Term t{i,None,{}};
            offsets(i,[&](Index v,Vec3 delta){
                if(map[v]!=UINT_MAX&&delta!=Vec3{})t.moves.push_back({map[v],delta});
            });
            if(t.moves.empty())continue;
            if((moves+=t.moves.size())>450000)return {};
            for(auto b:layout.driven)if(i==b.key){
                if(!b.layer){
                    // Do not fold an unmeasured primary into a shared detail.
                    if(b.group>Shared||(b.group>=EyeL&&!p.lids[b.group-EyeL].empty()))t.group=b.group;
                    break;
                }
                // Project onto the primary's measured stroke. Reject tiny
                // motions, isolated corners and keys that move both eyes
                // despite being bound to just one side.
                std::fill(y.begin(),y.end(),0.f);
                for(auto& d:t.moves)y[d.vertex]=d.offset[1];
                auto project=[&](const std::vector<Pair>& pairs){
                    float dot=0,norm=0;size_t closing=0;
                    for(auto pair:pairs){
                        float dy=y[pair.bottom]-y[pair.top];
                        closing+=dy>.02f*pair.travel;
                        dot+=dy*pair.travel;norm+=pair.travel*pair.travel;
                    }
                    if(!(norm>0)||closing*3<pairs.size()*2)return 0.f;
                    float stroke=dot/norm;
                    return std::isfinite(stroke)&&stroke>=.02f?stroke:0.f;
                };
                if(b.group==Shared&&p.lids[2].empty()){
                    float l=project(p.lids[0]),r=project(p.lids[1]);
                    if(l&&r){t.group=Shared;t.layerStroke=l;t.rightStroke=r;}
                    break;
                }
                float stroke=project(p.lids[b.group-EyeL]);
                if(!stroke)break;
                if(b.group!=Shared){
                    auto& other=p.lids[b.group==EyeL?1:0];
                    if(std::any_of(other.begin(),other.end(),[&](auto pair){
                        return std::abs(y[pair.bottom]-y[pair.top])>.2f*stroke*pair.travel;
                    }))break;
                }
                t.group=b.group;t.layerStroke=stroke;
            }
            p.terms.push_back(std::move(t));
        }
        return p;
    }
};
// The pose worker owns this pool. Each weak alias points into an immutable
// decoded model. Any surviving alias can stand in for the original source.
struct PlanCache {
    struct Entry {
        std::vector<std::weak_ptr<const Mesh>> sources;
        Layout layout;
        std::weak_ptr<const Plan> plan;
    };
    std::vector<Entry> entries;
    std::shared_ptr<const Plan> get(const std::shared_ptr<const Mesh>& mesh,const Layout& layout){
        for(auto& e:entries)std::erase_if(e.sources,[](const auto& s){return s.expired();});
        std::erase_if(entries,[](const Entry& e){return e.plan.expired()||e.sources.empty();});
        // Try all previously verified instances before reading any mesh data.
        for(auto& e:entries)if(e.layout==layout)
            for(auto& s:e.sources)if(s.lock()==mesh)return e.plan.lock();
        for(auto& e:entries)if(e.layout==layout){
            auto source=e.sources.front().lock();
            auto plan=e.plan.lock();
            if(source&&plan&&!plan->terms.empty()&&Builder::sameGeometry(*source,*mesh)){
                e.sources.push_back(mesh);
                return plan;
            }
        }
        auto plan=std::make_shared<const Plan>(Builder(*mesh).build(layout));
        entries.push_back({{mesh},layout,plan});
        return plan;
    }
};
// Positive clearance means outside for a brow, inside for a tooth. A hole
// between the lips has no projected skin and is allowed to show the teeth.
inline float clearance(const Surface& surface,const Points& points,Index sample,bool tooth){
    auto [x,y,z]=points[sample];float front=-INFINITY;
    for(auto [i,j,k]:surface.faces){
        auto& a=points[i];auto& b=points[j];auto& c=points[k];
        if(x<std::min({a[0],b[0],c[0]})||x>std::max({a[0],b[0],c[0]})||
           y<std::min({a[1],b[1],c[1]})||y>std::max({a[1],b[1],c[1]}))continue;
        const float bx=b[0]-a[0],by=b[1]-a[1],cx=c[0]-a[0],cy=c[1]-a[1];
        const float area=bx*cy-by*cx;
        if(area<=1.e-10f)continue;
        const float u=((x-a[0])*cy-(y-a[1])*cx)/area;
        const float v=((y-a[1])*bx-(x-a[0])*by)/area;
        if(u>=0&&v>=0&&u+v<=1)front=std::max(front,a[2]+u*(b[2]-a[2])+v*(c[2]-a[2]));
    }
    return std::isfinite(front)?(tooth?front-z:z-front):INFINITY;
}
// Batch the common no-contact check. Each skin triangle is bounded once,
// even when the mesh has many samples on its dental arches.
inline size_t intersections(const Surface& s,const Points& points,bool tooth,float tolerance,
                            std::array<Index,48>& hits){
    std::array<float,48> front;front.fill(-INFINITY);
    if(s.samples.size()>front.size())return 0;
    float left=FLT_MAX,right=-FLT_MAX,bottom=FLT_MAX,top=-FLT_MAX;
    for(auto id:s.samples){
        auto [x,y,z]=points[id];left=std::min(left,x);right=std::max(right,x);
        bottom=std::min(bottom,y);top=std::max(top,y);
    }
    for(auto [i,j,k]:s.faces){
        auto& a=points[i];auto& b=points[j];auto& c=points[k];
        float x0=std::min({a[0],b[0],c[0]}),x1=std::max({a[0],b[0],c[0]});
        if(x0>right||x1<left)continue;
        float y0=std::min({a[1],b[1],c[1]}),y1=std::max({a[1],b[1],c[1]});
        if(y0>top||y1<bottom)continue;
        float bx=b[0]-a[0],by=b[1]-a[1],cx=c[0]-a[0],cy=c[1]-a[1];
        float area=bx*cy-by*cx;
        if(area<=1.e-10f)continue;
        for(size_t v=0;v<s.samples.size();v++){
            auto& q=points[s.samples[v]];
            if(q[0]<x0||q[0]>x1||q[1]<y0||q[1]>y1)continue;
            float u=((q[0]-a[0])*cy-(q[1]-a[1])*cx)/area;
            float w=((q[1]-a[1])*bx-(q[0]-a[0])*by)/area;
            if(u>=0&&w>=0&&u+w<=1)front[v]=std::max(front[v],a[2]+u*(b[2]-a[2])+w*(c[2]-a[2]));
        }
    }
    size_t n=0;
    for(size_t i=0;i<s.samples.size();i++)if(std::isfinite(front[i])){
        Index id=s.samples[i];float depth=points[id][2]-front[i];
        if((tooth?depth:-depth)>tolerance)hits[n++]=id;
    }
    return n;
}
template<class Sample>inline float lidLimit(const std::vector<Pair>& pairs,float value,Sample sample){
    if(pairs.empty()||pairs.size()>16)return 1;
    // A global average misses a short corner. Use a lower quantile, ignoring
    // isolated mismatches from eyelashes. Never increase the authored stroke.
    std::array<float,16> limits{};
    size_t n=0;float total=0,weight=0;
    for(auto p:pairs){
        auto [gap,travel]=sample(p);
        if(!(travel>.0001f*p.travel))continue;
        float ratio=value+gap/travel;
        limits[n++]=ratio;
        total+=ratio*travel*travel;weight+=travel*travel;
    }
    if(n<5||!std::isfinite(total)||!std::isfinite(weight))return 1;
    std::sort(limits.begin(),limits.begin()+n);
    return std::clamp(std::min(total/weight,limits[n/5]),0.f,1.f);
}
inline float closureLimit(const std::vector<Pair>& pairs,const Points& current,float value){
    return lidLimit(pairs,value,[&](Pair p){
        return std::pair{current[p.top][1]-current[p.bottom][1],p.travel};
    });
}
inline float soften(float amount,float cap,float full){
    if(cap>=full||amount<=0)return amount;
    if(amount>=full||cap<=0)return cap;
    // Tangent to the identity below the knee, reaching the new endpoint at full input.
    float knee=cap*.68f;
    if(amount<=knee)return amount;
    float t=(amount-knee)/(full-knee);
    return knee+(amount-knee)/(1+t*(full-cap)/(cap-knee));
}
struct Change {Index key;float value;};
// Measure only the displacement added to the authored closed seam. Strips
// selected on Basis can contain a deliberate gap (lashes) or slight overlap.
// Neither is evidence that an unmodified eye needs a longer blink.
inline constexpr float blinkCeiling=1.5f;
inline float gap(const Points& points,Pair p){
    return (points[p.top][1]-points[p.bottom][1])/p.travel;
}
inline float extraStroke(const Plan& plan,size_t side,const Points& sculpt,const Points& motion){
    const auto& pairs=plan.lids[side];
    if(pairs.size()<5||pairs.size()>16)return 0;
    std::array<float,16> need{};
    size_t n=0;
    float safe=blinkCeiling-1;
    float lo=1e6f,hi=-1e6f;
    auto aligned=[&](Pair p,float weight){
        auto at=[&](int axis){
            return sculpt[p.top][axis]-sculpt[p.bottom][axis]+
                weight*(motion[p.top][axis]-motion[p.bottom][axis]);
        };
        return dist2(at(0),at(2))<=.0625f*p.travel*p.travel;
    };
    for(auto p:pairs){
        float base=gap(plan.rest,p),open=gap(sculpt,p);
        if(!std::isfinite(open)||!std::isfinite(base))return 0;
        // Even the earliest contact limits the extrapolation. Never deepen
        // an existing overlap, including at an asymmetric corner.
        safe=std::min(safe,open-std::min(1.f,base));
        if(std::abs(base-1)>.08f||!aligned(p,1))continue;
        need[n++]=open-base;
        float x=plan.rest[p.top][0];lo=std::min(lo,x);hi=std::max(hi,x);
    }
    if(n<5||n*5<pairs.size()*4||safe<=.005f)return 0;
    std::sort(need.begin(),need.begin()+n);
    // A single wandering lash does not qualify. Require a coherent opening
    // on most strips and stop at the typical authored seam or first contact.
    if(need[n/3]<.015f)return 0;
    float extra=std::min(safe,need[(n-1)/2]);
    size_t reliable=0;
    int support[2]{};
    for(auto p:pairs){
        // Reject vertical matches that would slide apart sideways or in depth.
        if(std::abs(gap(plan.rest,p)-1)>.08f||!aligned(p,1)||!aligned(p,1+extra))continue;
        ++reliable;
        if(side==Shared-EyeL){
            float x=plan.rest[p.top][0];
            if(x<lo+.45f*(hi-lo))++support[0];
            if(x>hi-.45f*(hi-lo))++support[1];
        }
    }
    if(reliable<5||reliable*5<pairs.size()*4)return 0;
    if(side==Shared-EyeL&&std::min(support[0],support[1])<3)return 0;
    return extra;
}
struct State {
    uint64_t revision=UINT64_MAX;
    Layout layout;
    std::shared_ptr<const Plan> geometry;
    const Plan& plan()const{
        static const Plan empty;
        return geometry?*geometry:empty;
    }
    Points pose,delta,trial;
    std::vector<float> weights,contribution;
    std::vector<Change> changes;
    struct Sculpt {size_t term;float base,current;};
    std::vector<Sculpt> sculpt;
    std::vector<std::string> names,enabled;
    std::vector<Index> dynamicTerms;
    struct Contact {
        Points pose,delta;
        float scale=1;
    };
    std::array<Contact,3> contacts;
    Surface candidates;
    std::array<bool,3> shortened{};
    std::array<float,3> extra{};
    float lastGain=-1;
    // Automatic smiles and half-blinks may already be compensated by the
    // closure formula. Compare only the sculpt against the same Basis strips.
    void measureStroke(){
        lastGain=-1;
        shortened={};
        extra={};
        if(sculpt.empty())return;
        const auto& plan=this->plan();
        trial=plan.rest;
        for(auto s:sculpt)if(s.current)
            for(auto& d:plan.terms[s.term].moves)add(trial[d.vertex],d.offset,s.current);
        if(!std::all_of(trial.begin(),trial.end(),valid))return;
        for(size_t i=0;i<plan.lids.size();i++){
            auto& pairs=plan.lids[i];
            // Compare the same strips, tolerating 0.15% of the blink stroke.
            shortened[i]=closureLimit(pairs,trial,0)+.0015f<closureLimit(pairs,plan.rest,0);
            if(shortened[i]||pairs.empty())continue;
            for(auto& t:plan.terms)if(t.group==EyeL+i&&!t.layerStroke){
                std::fill(delta.begin(),delta.end(),Vec3{});
                for(auto& d:t.moves)delta[d.vertex]=d.offset;
                extra[i]=extraStroke(plan,i,trial,delta);
                break;
            }
        }
    }
    void prepare(const Mesh& m,const RowSettings* row,const Control& cfg,uint64_t rev,
                 PlanCache* cache=nullptr,const std::shared_ptr<const Mesh>& source={}){
        if(rev==revision)return;
        Layout next;
        if(row&&m.relative&&m.count>=10&&!row->bindings.empty()&&(cfg.fitBlink||cfg.fitContact)){
            next=identify(m,*row,cfg);
            std::erase_if(next.driven,[&](auto b){return b.group<=Shared?!cfg.fitBlink:!cfg.fitContact;});
        }
        if(layout!=next){
            std::shared_ptr<const Plan> fresh;
            if(!next.driven.empty()&&next.driven.size()<=32)
                fresh=cache&&source.get()==&m?cache->get(source,next):
                    std::make_shared<const Plan>(Builder(m).build(next));
            geometry=std::move(fresh);
            layout=std::move(next);
            contacts={};
        }
        const auto& plan=this->plan();
        weights.resize(plan.terms.size());contribution.resize(weights.size());
        delta.resize(plan.rest.size());trial.resize(delta.size());
        sculpt.clear();
        if(row&&std::any_of(plan.lids.begin(),plan.lids.end(),[](const auto& p){return !p.empty();})){
            InputPose rest;rest.mode="manual";rest.base=cfg.manual;
            auto base=resolvePose(rest,row,cfg,0,&m);
            for(size_t j=0;j<plan.terms.size();j++){
                auto& t=plan.terms[j];
                // The blink's own starting weight is accounted for in solve().
                if(t.group>=EyeL&&t.group<=Shared&&!t.layerStroke)continue;
                float w=base.weight(m.keys[t.key]);
                sculpt.push_back({j,w,w});
            }
        }
        measureStroke();
        revision=rev;
    }
    void atScale(float factor){
        for(size_t i=0;i<pose.size();i++){trial[i]=pose[i];add(trial[i],delta[i],factor-1);}
    }
    // Compare the actual deformed points, not channel names. Earlier eye or
    // mouth corrections can alter a brow triangle even at constant brow input.
    float cachedContact(Group g){
        const auto& ids=plan().surface[g-Seal].vertices;
        if(ids.empty())return contact(g);
        auto& prev=contacts[g-Seal];
        size_t i=0;
        if(prev.pose.size()==ids.size()&&prev.delta.size()==ids.size()){
            while(i<ids.size()&&prev.pose[i]==pose[ids[i]]&&prev.delta[i]==delta[ids[i]])++i;
            if(i==ids.size())return prev.scale;
        }
        prev.pose.resize(ids.size());prev.delta.resize(ids.size());
        for(;i<ids.size();i++){
            prev.pose[i]=pose[ids[i]];prev.delta[i]=delta[ids[i]];
        }
        return prev.scale=contact(g);
    }
    float contact(Group g){
        const auto& plan=this->plan();
        float scale=1;
        if(g==Seal)for(auto p:plan.seam){
            auto a=p.top,b=p.bottom;
            float overlap=pose[b][1]-pose[a][1],loss=delta[b][1]-delta[a][1];
            if(overlap<.0015f*p.travel||loss<=0)continue;
            float back=std::min(1.f,overlap/loss);
            auto diff=[&](int c){return pose[a][c]-pose[b][c]-back*(delta[a][c]-delta[b][c]);};
            if(dist2(diff(0),diff(2))<.04f*p.travel*p.travel)scale=std::min(scale,1-back);
        }
        auto& region=plan.surface[g-Seal];
        if(!scale||region.samples.empty())return scale;
        // Only constrain a newly crossed, covered surface. Ignore a pre-existing
        // sculpt intersection and naturally exposed teeth in the mouth opening.
        std::array<Index,48> hits{};
        if(scale<1)atScale(scale);
        const float tolerance=plan.unit*.0025f;
        size_t n=intersections(region,scale<1?trial:pose,g==Seal,tolerance,hits);
        if(!n)return scale;
        atScale(0);
        // During the search all points move along line segments between
        // trial (0) and pose (1). Keep every triangle whose swept XY bounds
        // overlap any possible hit. Preserve face order and the exact test.
        float left=FLT_MAX,right=-FLT_MAX,bottom=FLT_MAX,top=-FLT_MAX;
        for(size_t i=0;i<n;i++){
            auto id=hits[i];
            left=std::min({left,trial[id][0],pose[id][0]});
            right=std::max({right,trial[id][0],pose[id][0]});
            bottom=std::min({bottom,trial[id][1],pose[id][1]});
            top=std::max({top,trial[id][1],pose[id][1]});
        }
        candidates.faces.clear();
        for(auto face:region.faces){
            auto outside=[&](auto test){
                for(auto v:face)if(!test(trial[v])||!test(pose[v]))return false;
                return true;
            };
            if(outside([&](auto& v){return v[0]<left;})||outside([&](auto& v){return v[0]>right;})||
               outside([&](auto& v){return v[1]<bottom;})||outside([&](auto& v){return v[1]>top;}))continue;
            candidates.faces.push_back(face);
        }
        size_t kept=0;
        std::array<float,48> margin{};
        for(size_t i=0;i<n;i++){
            float d=clearance(candidates,trial,hits[i],g==Seal);
            if(std::isfinite(d)&&d>=-tolerance){
                // Use the same tolerance as the hit test. A near-flush sample
                // can start just below zero. Do not deepen it or request a
                // clearance that would require changing the sculpt itself.
                float depth=-clearance(candidates,pose,hits[i],g==Seal);
                margin[kept]=d<0?d:std::min({d*.3f,plan.unit*.01f,std::max(0.f,depth)*.3f});
                hits[kept++]=hits[i];
            }
        }
        if(!kept)return scale;
        float lo=0,hi=scale;
        for(int step=0;step<7;step++){
            float mid=(lo+hi)*.5f;
            auto move=[&](Index id){trial[id]=pose[id];add(trial[id],delta[id],mid-1);};
            if(kept+3*candidates.faces.size()>=pose.size())atScale(mid);
            else{
                for(size_t i=0;i<kept;i++)move(hits[i]);
                for(auto face:candidates.faces)for(auto id:face)move(id);
            }
            bool safe=true;
            for(size_t i=0;i<kept;i++)if(clearance(candidates,trial,hits[i],g==Seal)<margin[i]){safe=false;break;}
            (safe?lo:hi)=mid;
        }
        return lo;
    }
    struct Stroke {
        float separate{},shared{};
        float target(float factor)const{return (separate+shared)*factor;}
    };
    float blinkFactor(const Mesh& m,Group g,float gain,Stroke& stroke){
        const auto& plan=this->plan();
        auto& pairs=plan.lids[g-EyeL];
        if(pairs.empty())return 1;
        bool sculpted=shortened[g-EyeL];
        float amount=0,largest=0,full=1;
        size_t layers=0;
        for(size_t j=0;j<weights.size();j++){
            auto& t=plan.terms[j];if(t.group!=g&&!t.rightStroke)continue;
            if(!t.layerStroke){
                auto& key=m.keys[t.key];
                full=std::min(1.f,key.high)-std::max(0.f,initialWeight(key));
            }
            if(contribution[j]<=0)continue;
            float move=contribution[j]*t.stroke(g);
            (t.rightStroke?stroke.shared:stroke.separate)+=move;
            amount+=move;largest=std::max(largest,move);++layers;
        }
        if((!sculpted&&layers<2)||!(amount>0))return 1;
        // Use the actual combined movement at each strip. The primary can
        // reach zero during a smile. Scale only the movable increments.
        std::fill(delta.begin(),delta.end(),Vec3{});
        for(size_t j=0;j<weights.size();j++)if((plan.terms[j].group==g||plan.terms[j].rightStroke)&&contribution[j]>0)
            for(auto& d:plan.terms[j].moves)add(delta[d.vertex],d.offset,contribution[j]);
        if(!sculpted){
            // Preserve the original closed seam, including small overlaps.
            // Only remove new excess from stacking, fading out at a solo key.
            float factor=lidLimit(pairs,1.f,[&](Pair p){
                float gap=pose[p.top][1]-pose[p.bottom][1];
                float rest=plan.rest[p.top][1]-plan.rest[p.bottom][1];
                float allowed=std::max(0.f,p.travel-rest)+.01f*p.travel;
                return std::pair{gap+allowed,delta[p.bottom][1]-delta[p.top][1]};
            });
            return std::max(factor,largest/amount);
        }
        float cap=lidLimit(pairs,amount,[&](Pair p){
            return std::pair{pose[p.top][1]-pose[p.bottom][1],
                             (delta[p.bottom][1]-delta[p.top][1])/amount};
        });
        return soften(amount,cap,std::max(amount,full*std::min(gain,1.f)))/amount;
    }
    // A bilateral squint has one weight, even when the two blink keys are
    // independent. Solve both sides on the same input before changing either.
    std::array<float,3> lidFactors(const Mesh& m,float gain){
        Stroke sides[2]{};
        std::array<float,3> factor{1,1,1};
        for(int s=0;s<2;s++)factor[s]=blinkFactor(m,Group(EyeL+s),gain,sides[s]);
        // Keep the less constrained eye's share where possible. The common
        // motion cannot exceed either target even with its solo keys at zero.
        float shared=std::max(factor[0],factor[1]);
        for(int s=0;s<2;s++)if(sides[s].shared>0)
            shared=std::min(shared,sides[s].target(factor[s])/sides[s].shared);
        for(int s=0;s<2;s++){
            auto a=sides[s];
            if(a.separate>0&&a.shared>0&&shared!=factor[s])
                factor[s]=std::clamp((a.target(factor[s])-shared*a.shared)/a.separate,0.f,1.f);
        }
        factor[2]=shared;
        return factor;
    }
    // Called after the existing joint shortening pass. Only the automatic
    // primary may take up the remaining gap. Detail weights stay untouched.
    void finishBlink(const Mesh& m,Group eye,float gain){
        const auto& p=plan();
        const auto side=eye-EyeL;
        float budget=extra[side];
        if(!(budget>0)||gain<.99999f)return;
        size_t primary=weights.size();
        float amount=0;
        for(size_t j=0;j<weights.size();j++){
            auto& t=p.terms[j];
            if((t.group!=eye&&!t.rightStroke)||contribution[j]<=0)continue;
            if(!t.layerStroke)primary=j;
            amount+=contribution[j]*t.stroke(eye);
        }
        if(primary==weights.size())return;
        auto& t=p.terms[primary];auto& k=m.keys[t.key];
        if(std::any_of(changes.begin(),changes.end(),[&](auto c){return c.key==t.key;}))return;
        WeightRange range{k.low,k.high};
        if(!range.unit()&&k.high<=1)return;
        float full=1-std::max(0.f,initialWeight(k));
        if(!(full>0)||weights[primary]>1)return;
        float phase=std::min({1.f,gain,amount/full});
        if(phase<=.7f)return;
        auto smooth=[](float v){v=std::clamp(v,0.f,1.f);return v*v*(3-2*v);};
        budget*=smooth((phase-.7f)/.3f)*smooth(contribution[primary]/(.2f*full));
        // Recheck the actual combined pose, after smile, squint, held keys
        // and the other eye. Leave room for the still-open part of the blink.
        for(auto pair:p.lids[side])
            budget=std::min(budget,gap(pose,pair)+std::max(0.f,1-gap(p.rest,pair))-(1-phase)*full);
        auto bounds=range.expanded(2);
        float result=std::min({weights[primary]+budget,blinkCeiling,bounds.high});
        if(!(result>weights[primary]+1e-5f))return;
        changes.push_back({t.key,result});
        for(auto& d:t.moves)add(pose[d.vertex],d.offset,result-weights[primary]);
    }
    void solve(const Mesh& m,float gain){
        const auto& plan=this->plan();
        changes.clear();
        if(std::none_of(contribution.begin(),contribution.end(),[](float x){return x>0;}))return;
        pose=plan.rest;
        bool active[Groups]{};
        for(size_t j=0;j<weights.size();j++){
            auto& t=plan.terms[j];
            if(contribution[j]>0)active[t.group]=true;
            if(weights[j])for(auto& d:t.moves)add(pose[d.vertex],d.offset,weights[j]);
        }
        if(!std::all_of(pose.begin(),pose.end(),valid))return;
        const bool coupled=active[Shared]&&plan.lids[2].empty();
        std::array<float,3> factors{};
        if(coupled)factors=lidFactors(m,gain);
        for(int g=EyeL;g<Groups;g++)if(active[g]){
            float factor=1;
            Index only=0;
            if(g<=Shared){
                Stroke stroke;
                factor=coupled?factors[g-EyeL]:blinkFactor(m,Group(g),gain,stroke);
            }else{
                if(plan.surface[g-Seal].samples.empty()&&(g!=Seal||plan.seam.empty()))continue;
                std::fill(delta.begin(),delta.end(),Vec3{});
                for(size_t j=0;j<weights.size();j++)if(plan.terms[j].group==g&&contribution[j]>0)
                    for(auto& d:plan.terms[j].moves)add(delta[d.vertex],d.offset,contribution[j]);
                factor=cachedContact(Group(g));
                // Prefer reducing vertical travel alone when it also clears
                // the whole brow. Keep the expression's angle if possible.
                if(g!=Seal&&factor<1){
                    Index primary=layout.brows[g-BrowL];
                    size_t down=weights.size();bool other=false;
                    for(size_t j=0;j<weights.size();j++)if(plan.terms[j].group==g&&contribution[j]>0){
                        if(plan.terms[j].key==primary)down=j;else other=true;
                    }
                    if(down<weights.size()&&other){
                        std::fill(delta.begin(),delta.end(),Vec3{});
                        for(auto& d:plan.terms[down].moves)add(delta[d.vertex],d.offset,contribution[down]);
                        float candidate=contact(Group(g));
                        if(candidate<1){
                            atScale(candidate);
                            std::array<Index,48> hits;
                            if(!intersections(plan.surface[g-Seal],trial,false,plan.unit*.0025f,hits)){
                                factor=candidate;only=primary;
                            }
                        }
                    }
                }
            }
            if(!(factor>=0&&factor<.99999f))continue;
            for(size_t j=0;j<weights.size();j++)if(plan.terms[j].group==g&&contribution[j]>0){
                if(only&&plan.terms[j].key!=only)continue;
                float remove=contribution[j]*(1-factor);
                changes.push_back({plan.terms[j].key,weights[j]-remove});
                for(auto& d:plan.terms[j].moves)add(pose[d.vertex],d.offset,-remove);
            }
        }
        for(int g=EyeL;g<=Shared;g++)if(active[g]&&extra[g-EyeL]>0)finishBlink(m,Group(g),gain);
    }
    // Caller supplies the already resolved, per-instance lease state. Never
    // feed corrections into native signals, presets, saved keys or smoothing.
    struct NoPreview {bool operator()(Index)const{return false;}};
    template<class Held,class Fixed=NoPreview>
    void adjust(const Mesh& m,RowPose& out,const RowSettings& row,
                const Control& cfg,float gain,Held held,Fixed fixed={}){
        const auto& plan=this->plan();
        if(plan.terms.empty())return;
        // Editor previews and fixed preset keys can change without a profile
        // revision. Returning to Follow must also restore the original stroke.
        bool changed=false;
        for(auto& s:sculpt){
            auto key=plan.terms[s.term].key;
            float w=fixed(key)?out.weight(m.keys[key]):s.base;
            if(s.current!=w){s.current=w;changed=true;}
        }
        if(changed)measureStroke();
        bool dirty=lastGain!=gain;
        // Most meshes have hundreds of static sculpt keys but only a few
        // animated ones. Compare the exact sorted names, never the map address.
        // Muted keys also depend on enabled, even with no explicit weight.
        const bool remap=lastGain<0||names.size()!=out.weights.size()||enabled.size()!=out.enabled.size()||
            !std::equal(enabled.begin(),enabled.end(),out.enabled.begin())||
            !std::equal(names.begin(),names.end(),out.weights.begin(),
                [](const auto& name,const auto& item){return name==item.first;});
        auto update=[&](Index j){
            const auto& term=plan.terms[j];
            auto id=term.key;auto g=term.group;
            auto& k=m.keys[id];
            float value=out.weight(k),amount=0;
            if(g!=None&&value>0&&out.weights.contains(k.name)&&!cfg.manual.contains(k.name)&&
               !row.manual.contains(k.name)&&!row.following.contains(k.name)&&!held(id))
                amount=std::max(0.f,value-std::max(0.f,initialWeight(k)));
            if(value!=weights[j]||amount!=contribution[j])dirty=true;
            weights[j]=value;contribution[j]=amount;
        };
        if(remap){
            names.clear();dynamicTerms.clear();
            enabled.assign(out.enabled.begin(),out.enabled.end());
            for(auto& [name,_]:out.weights)names.push_back(name);
            for(Index j=0;j<weights.size();j++){
                auto& k=m.keys[plan.terms[j].key];
                if(k.mute?out.enabled.contains(k.name):out.weights.contains(k.name))dynamicTerms.push_back(j);
                update(j); // also restore keys removed since the previous pose
            }
        }else{
            for(auto j:dynamicTerms)update(j);
        }
        if(dirty){solve(m,gain);lastGain=gain;}
        for(auto c:changes){
            auto& name=m.keys[c.key].name;
            out.weights.at(name)=c.value;
            if(c.value>1)out.allowExtension(name,c.value);
        }
    }
};
}
