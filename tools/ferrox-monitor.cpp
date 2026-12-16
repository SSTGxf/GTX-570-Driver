#include "gtx570/probe_evidence.hpp"
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <string>

int main(int argc,char **argv)
{
    if(argc>2) {std::cerr<<"Usage: ferrox-monitor [debugger-log.txt|-]\n";return 2;}
    std::ifstream file;
    std::istream *input=&std::cin;
    if(argc==2 && std::string(argv[1])!="-") {
        file.open(argv[1]);if(!file){std::cerr<<"Cannot open log\n";return 2;}
        input=&file;
    }
    std::map<std::uint32_t,std::uint64_t> seen;
    std::map<std::uint32_t,ferrox::ProbeEvidence> evidence;
    std::string line;
    unsigned long long valid=0,missing=0,malformed=0;
    while(std::getline(*input,line)) {
        ferrox::TraceLine t{};
        if(!ferrox::parse_trace(line,t)) {
            if(line.find("FerroxTrace ")!=std::string::npos) ++malformed;
            if(line.find("FerroxInit v=1 ")!=std::string::npos)
                std::cout<<line<<" [unqualified initialization evidence]\n";
            continue;
        }
        evidence[t.id].accept(t);
        auto &last=seen[t.id];
        const auto order=ferrox::trace_order(last,t.seq);
        if(order==ferrox::TraceOrder::stale) {
            std::cerr<<"Duplicate/out-of-order record adapter "<<t.id<<" seq "<<t.seq<<"\n";
            continue;
        }
        if(order==ferrox::TraceOrder::gap) {
            ++missing;std::cerr<<"Missing trace records adapter "<<t.id<<" before "<<t.seq<<"\n";
        }
        last=t.seq;++valid;
        std::cout<<"adapter="<<t.id<<" seq="<<t.seq<<" "<<ferrox::event_name(t.event)
                 <<" status=0x"<<std::hex<<std::setw(8)<<std::setfill('0')<<t.status
                 <<std::dec<<" phase="<<t.phase<<" reset="<<t.reset;
        if(t.event==3 && t.status==0)
            std::cout<<" PCI-device=0x"<<std::hex<<t.x<<" BOOT0=0x"<<t.y<<std::dec;
        if(t.event==4 && t.status==0)
            std::cout<<" POST="<<t.x<<"x"<<t.y;
        if(t.event==5) {
            std::cout<<" verified-gates=0x"<<std::hex<<t.x<<" missing-gates=0x"<<t.y<<std::dec;
            if(t.status==0xc00000bbu) std::cout<<" [diagnostic refusal or unsupported hardware]";
        }
        if(t.event==7) std::cout<<" requested-power-state="<<t.x;
        if(t.event==10 && t.status==0) std::cout<<" controller-reported-MiB="<<t.x<<" active-partitions="<<t.y;
        if(t.event==11 && t.status==0) std::cout<<" candidate-temperature-C="<<t.x;
        if(t.event==12 && t.status==0) std::cout<<" raw-tach-count="<<t.x<<" period="<<t.y;
        if(t.event==13) std::cout<<" DCB-target="<<t.x<<" HPD-state="<<t.y;
        if((t.event==14 || t.event==15) && t.status==0)
            std::cout<<" PCIe-Gen"<<t.x<<" x"<<t.y;
        if(t.event==16 && t.status==0)
            std::cout<<" subsystem-vendor=0x"<<std::hex<<std::setw(4)<<(t.x&65535u)<<" subsystem-device=0x"<<std::setw(4)<<(t.x>>16)<<" revision=0x"<<t.y<<std::dec;
        if(t.event==17 && t.status==0)
            std::cout<<" PMC-enable=0x"<<std::hex<<t.x<<std::dec
                <<" graphics="<<((t.y&0x1000u)?"enabled":"disabled")
                <<" fifo="<<((t.y&0x100u)?"enabled":"disabled")
                <<" copy0="<<((t.y&0x40u)?"enabled":"disabled")
                <<" copy1="<<((t.y&0x80u)?"enabled":"disabled")
                <<" display="<<((t.y&0x40000000u)?"enabled":"disabled")
                <<" [enable bits only; readiness unverified]";
        if(t.event==18 && t.status==0)
            std::cout<<" ROM-bytes="<<t.x<<" CRC32=0x"<<std::hex<<std::setw(8)<<t.y<<std::dec;
        if(t.event==19 && !t.status) {
            if(t.x) std::cout<<" GPC-kHz="<<t.x;
            if(t.y) std::cout<<" memory-domain-kHz="<<t.y;
        }
        if(t.event==20 && !t.status)
            std::cout<<" FBP-slots="<<(t.y&255u)<<" disabled-mask=0x"<<std::hex<<t.x
                     <<std::dec<<" stock-layout="<<((t.y&256u)?"yes":"no");
        if(t.event==21 && t.x<=8) {
            constexpr const char *steps[]={"entry","resources","PCI configuration","D0/decode",
                "BAR0 assignment","bus translation","mapping","BOOT0","identified"};
            std::cout<<" checkpoint="<<steps[t.x];
        }
        if(t.event>=10 && t.event<=20 && t.status!=0) std::cout<<" [unavailable]";
        std::cout<<'\n'<<std::flush;
    }
    if(input->bad()) {std::cerr<<"Input read failure\n";return 2;}
    std::cerr<<"Records="<<valid<<" sequence-gaps="<<missing<<" malformed="<<malformed
             <<"\nNative readings above are one-shot diagnostic candidates, not validated live metrics. RPM, power and utilization: unavailable.\n";
    for(const auto &entry:evidence)
        std::cerr<<"Adapter "<<entry.first<<": "<<ferrox::probe_verdict_name(entry.second.verdict)
                 <<" (diagnostic evidence only)\n";
    // Nonzero for unusable captures so CI/lab automation cannot mistake
    // a printed verdict for a successful qualification.
    if(!valid || missing || malformed) return 1;
    for(const auto &entry:evidence) {
        const auto v=entry.second.verdict;
        if(v!=ferrox::ProbeVerdict::identity_only &&
           v!=ferrox::ProbeVerdict::identity_and_post) return 1;
    }
    return 0;
}
