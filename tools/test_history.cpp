#include "EditHistory.h"
#include "FilterSettings.h"
#include <cstdio>
#include <stdexcept>
void check(bool b,const char* s){if(!b)throw std::runtime_error(s);}
int main(){try{
    EditHistory<int> h; h.reset(0);
    check(!h.canUndo()&&!h.canRedo(),"new history must be empty");
    for(int i=1;i<=30;++i)h.observe(i,true);
    h.observe(30,false);check(h.undo()==0,"one drag must be one action");check(!h.canUndo(),"drag made multiple actions");
    check(h.redo()==30,"redo lost end value");
    h.observe(0,true);h.observe(30,false);check(h.undo()==0,"cancelled drag must not create an action");
    h.observe(10,false);check(!h.canRedo(),"new edit must clear redo");
    for(int i=11;i<=200;++i)h.observe(i,false);
    int n=0;while(h.undo())++n;check(n==100,"history must be bounded");
    h.reset(5);check(!h.canUndo(),"opening a shot must clear history");
    EditHistory<FilterSettings> filters;FilterSettings s;filters.reset(s);
    s.finishing.vignette=true;s.defirefly.enabled=true;filters.observe(s,false);
    auto old=filters.undo();check(old&&!old->finishing.vignette&&!old->defirefly.enabled,"filter settings roundtrip");
    check(filters.redo()==s,"filter redo roundtrip");
    auto beforeGrade=s;
    s.grade.curvesEnabled=true;s.grade.curves[0].count=3;s.grade.curves[0].points={{{0,0},{.25f,.3f},{1,1}}};
    filters.observe(s,true);s.grade.curves[0].points[1].y=.4f;filters.observe(s,false);
    check(filters.undo()==beforeGrade,"curve drag undo must restore all control points");
    check(filters.redo()==s,"curve drag redo must restore final position");
    beforeGrade=s;s.grade.mixerEnabled=true;s.grade.mixer[7].hue=25;s.grade.mixer[0].softness=.8f;filters.observe(s,false);
    check(filters.undo()==beforeGrade&&filters.redo()==s,"mixer undo/redo must retain all bands");
    beforeGrade=s;s.grade.wheelsEnabled=true;s.grade.wheels[1]={225,.4f,-.3f};s.grade.wheelBlend=2;filters.observe(s,false);
    check(filters.undo()==beforeGrade&&filters.redo()==s,"wheel undo/redo must retain tint and tonal ranges");
    auto beforeMasks=s;s.masks[0].source=5;s.masks[0].path="mask.1001.exr";s.masks[0].cryptoIds="3f800000";s.masks[8].invert=true;filters.observe(s,false);
    check(filters.undo()==beforeMasks&&filters.redo()==s,"common masks undo/redo includes sources, selections and controls");
    auto beforeFrame=s;s.reframe.enabled=true;s.reframe.rotation=23;s.reframe.width=.6f;filters.observe(s,false);
    check(filters.undo()==beforeFrame&&filters.redo()==s,"reframe history");
    puts("PASS history: coalescing, cancelled drag, redo invalidation, bound, filter state");return 0;
}catch(const std::exception& e){fprintf(stderr,"FAIL %s\n",e.what());return 1;}}
