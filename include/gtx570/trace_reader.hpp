#pragma once
#include <array>
#include <charconv>
#include <cstdint>
#include <string_view>
#include <system_error>

namespace ferrox {
struct TraceLine {
    std::uint32_t id{}, event{}, status{}, phase{}, reset{}, x{}, y{};
    std::uint64_t seq{};
};
inline bool parse_u64(std::string_view s, std::uint64_t &out, int base=10)
{
    if(s.empty()) return false;
    const auto r=std::from_chars(s.data(),s.data()+s.size(),out,base);
    return r.ec==std::errc{} && r.ptr==s.data()+s.size();
}
inline bool parse_trace(std::string_view line, TraceLine &out)
{
    constexpr std::string_view marker="FerroxTrace v=1 ";
    const auto at=line.find(marker);
    if(at==std::string_view::npos) return false;
    line.remove_prefix(at+marker.size());
    constexpr std::array<std::string_view,8> keys{
        "id=","seq=","event=","status=","phase=","reset=","x=","y="};
    std::array<std::uint64_t,8> v{};
    for(std::size_t i=0;i<keys.size();++i) {
        if(!line.starts_with(keys[i])) return false;
        line.remove_prefix(keys[i].size());
        auto end=line.find_first_of(" \t\r\n");
        const auto token=line.substr(0,end);
        if(!parse_u64(token,v[i],i==3?16:10) ||
           (i!=1 && v[i]>UINT32_MAX) || (i==3 && token.size()!=8))
            return false;
        if(i+1<keys.size()) {
            if(end==std::string_view::npos || line[end]!=' ') return false;
            line.remove_prefix(end+1);
        } else if(end!=std::string_view::npos &&
                  line.substr(end).find_first_not_of(" \t\r\n")!=std::string_view::npos)
            return false;
    }
    if(!v[1] || v[2]<1 || v[2]>21 || v[4]>5 || v[5]>1) return false;
    out={static_cast<std::uint32_t>(v[0]),static_cast<std::uint32_t>(v[2]),
         static_cast<std::uint32_t>(v[3]),static_cast<std::uint32_t>(v[4]),
         static_cast<std::uint32_t>(v[5]),static_cast<std::uint32_t>(v[6]),
         static_cast<std::uint32_t>(v[7]),v[1]};
    return true;
}
enum class TraceOrder { first, contiguous, gap, stale };
inline TraceOrder trace_order(std::uint64_t prev,std::uint64_t next)
{
    if(!prev) return next==1?TraceOrder::first:TraceOrder::gap;
    if(next<=prev) return TraceOrder::stale;
    return next-prev==1?TraceOrder::contiguous:TraceOrder::gap;
}
inline const char *event_name(std::uint32_t event)
{
    constexpr const char *names[]={"unknown","add","start","identify","post",
        "start-result","stop","power","remove","present-rejected","vram-probe","temperature-probe","tach-probe","hpd-probe","pcie-link","pcie-max","board-id","engine-enable","rom-fingerprint",
        "clock-probe","memory-layout","identify-step"};
    return event<sizeof(names)/sizeof(*names)?names[event]:names[0];
}
}
