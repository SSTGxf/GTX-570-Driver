#include "gtx570/display_session.h"
#include "check.h"
int main()
{
    FX_DISPLAY_SESSION s{};FX_PATH_REQUEST p{0,1,4,4,16,FxBgrx,1,1,1,1};
    CHECK(!fx_session_commit(&s,&p,1));
    s.path.ready=1;s.path.target=1;s.path.layout={4,4,16,FxBgrx};
    CHECK(!fx_session_visibility(&s,0,1));
    CHECK(fx_session_commit(&s,&p,1));
    CHECK(fx_session_visibility(&s,0,1) && s.visible);
    CHECK(fx_session_commit(&s,nullptr,0) && !s.committed && !s.visible);
    CHECK(fx_session_commit(&s,&p,1));
    fx_session_invalidate(&s,1);CHECK(!s.path.ready && !s.visible && !s.committed);
    CHECK(!fx_session_commit(&s,nullptr,0));
    FX_MOVE m{0,0,{1,1,4,4}},out{};
    FX_RECT d{0,0,4,4},copy{};
    CHECK(!fx_capture_rects(s.path.layout,&m,1,&d,1,&out,0,&copy,1));
    CHECK(fx_capture_rects(s.path.layout,&m,1,&d,1,&out,1,&copy,1));
    m.dst.right=5;CHECK(!fx_capture_rects(s.path.layout,&m,1,&d,1,&out,1,&copy,1));
    CHECK(out.dst.right==4);
    return 0;
}
