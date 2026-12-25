#include "network/http_get.hpp"
#include "network/net_platform.hpp"
#include "core/logger.hpp"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <cstdlib>
#include <cctype>
#include <ctime>

#if defined(WOWEE_PS4)
#include <orbis/Sysmodule.h>
#include <orbis/Net.h>
#include <orbis/Http.h>
#include <orbis/Ssl.h>
#include <poll.h>
#include <climits>
#include <cstdio>
#include <openssl/rand.h>
#include <mbedtls/ssl.h>
#include <mbedtls/entropy.h>
#include <mbedtls/net_sockets.h>
#include <mbedtls/platform_time.h>
#include <psa/crypto.h>
#include "logo_roots.hpp"

extern "C" int mbedtls_hardware_poll(void*,unsigned char* dst,size_t bytes,size_t* supplied) {
    *supplied=0;
    if(bytes>INT_MAX || RAND_bytes(dst,int(bytes))!=1)return MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;
    *supplied=bytes;
    return 0;
}
#include <mutex>
// This SDK declares both exports with placeholder parameter lists.
extern "C" int32_t closeCoverSsl(int32_t) __asm__("sceSslTerm");
extern "C" int32_t setCoverReceiveTimeout(int32_t, uint32_t) __asm__("sceHttpSetRecvTimeOut");
#elif defined(WOWEE_HAVE_OPENSSL)
#include <openssl/ssl.h>
#include <openssl/err.h>
#include <openssl/x509v3.h>
#endif

namespace wowee::network {
namespace {

struct Url { std::string host, path; uint16_t port = 80; bool tls = false; bool ok = false; };

Url parseUrl(const std::string& u) {
    Url r;
    if (u.size()>2048 || u.find_first_of(" \r\n\t")!=std::string::npos ||
        u.find(char(0))!=std::string::npos) return r;
    std::string pre = "http://";
    if (u.compare(0, pre.size(), pre) != 0) {
        pre = "https://";
        if (u.compare(0, pre.size(), pre) != 0) return r;
        r.tls = true;
        r.port = 443;
    }
    std::string rest = u.substr(pre.size());
    size_t slash = rest.find('/');
    std::string hostport = rest.substr(0, slash);
    r.path = slash == std::string::npos ? "/" : rest.substr(slash);
    size_t colon = hostport.find(':');
    r.host = hostport.substr(0, colon);
    if (colon != std::string::npos) {
        auto port=hostport.substr(colon+1);
        if (port.empty() || port.size()>5 || port.find_first_not_of("0123456789")!=std::string::npos) return r;
        int value=std::atoi(port.c_str());
        if(value<1 || value>65535)return r;
        r.port=static_cast<uint16_t>(value);
    }
    r.ok = !r.host.empty() && r.host.find_first_of("@?#") == std::string::npos;
    return r;
}

#ifndef WOWEE_PS4
// Waits for the fd; false on abort/timeout/error.
bool waitFd(socket_t fd, bool write, const std::atomic<bool>& abort, int totalMs) {
    for (int waited = 0; waited < totalMs; waited += 100) {
        if (abort.load()) return false;
        fd_set set; FD_ZERO(&set); FD_SET(fd, &set);
        struct timeval tv{0, 100000};
        int r = ::select(static_cast<int>(fd) + 1, write ? nullptr : &set, write ? &set : nullptr, nullptr, &tv);
        if (r > 0) return true;
        if (r < 0) return false;
    }
    return false;
}

#endif
#ifdef WOWEE_PS4
struct RunningRequest {
    std::mutex lock;
    const std::atomic<bool>* cancel = nullptr;
    int32_t request = -1;
} running;

class ActiveRequest {
public:
    ActiveRequest(int32_t id, const std::atomic<bool>& cancel) : id_(id) {
        std::lock_guard<std::mutex> guard(running.lock);
        running.cancel=&cancel;
        running.request=id;
    }
    ~ActiveRequest() {
        std::lock_guard<std::mutex> guard(running.lock);
        if (running.request==id_) {
            running.request=-1;
            running.cancel=nullptr;
        }
    }
private:
    int32_t id_;
};

// SceHttp removes transfer framing. Return the final HTTP status together
// with its decoded payload so the common status check can reject error pages.
bool fetchPs4Native(const Url& u, const std::string& url, std::vector<uint8_t>& raw, const std::atomic<bool>& abort, size_t maxBytes) {
    static const bool loaded = []{
        net::ensureInit();
        // initSystem already loaded Net, initialized it and created its DNS pool.
        const auto sslRc=sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_SSL);
        const auto httpRc=sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_HTTP);
        LOG_INFO("[LOGO] Module load SSL=",sslRc," HTTP=",httpRc);
        return true;
    }();
    (void)loaded;
    if (abort.load()) return false;
    struct Handles {
        int32_t pool=-1, ssl=-1, http=-1, tpl=-1, conn=-1, req=-1;
        ~Handles() {
            if(req>=0)sceHttpDeleteRequest(req);
            if(conn>=0)sceHttpDeleteConnection(conn);
            if(tpl>=0)sceHttpDeleteTemplate(tpl);
            if(http>=0)sceHttpTerm(http);
            if(ssl>=0)closeCoverSsl(ssl);
            if(pool>=0)sceNetPoolDestroy(pool);
        }
    } h;
    auto failed=[&](const char* stage,int32_t rc) {
        if(!abort.load()) {
            int32_t last=0;
            if(h.req>=0)sceHttpGetLastErrno(h.req,&last);
            LOG_WARNING("[LOGO] ",u.tls?"HTTPS":"HTTP"," stage=",stage," code=",rc," errno=",last);
        }
        return false;
    };
    if((h.pool=sceNetPoolCreate("wowps_http",256*1024,0))<0)return failed("net-pool",h.pool);
    if((h.ssl=sceSslInit(512*1024))<0)return failed("ssl",h.ssl);
    if((h.http=sceHttpInit(h.pool,h.ssl,256*1024))<0)return failed("http",h.http);
    if((h.tpl=sceHttpCreateTemplate(h.http,"WoWPS/3.0 (PlayStation 4)",ORBIS_HTTP_VERSION_1_1,0))<0)
        return failed("template",h.tpl);
    const auto resolve=sceHttpSetResolveTimeOut(h.tpl,1500000u);
    const auto connect=sceHttpSetConnectTimeOut(h.tpl,2000000u);
    const auto recv=setCoverReceiveTimeout(h.tpl,1800000u);
    const auto send=sceHttpSetSendTimeOut(h.tpl,1500000u);
    if(resolve<0 || connect<0 || recv<0 || send<0)
        LOG_WARNING("[LOGO] Timeout options dns=",resolve," connect=",connect," receive=",recv," send=",send);
    // Use the original DNS name for TLS and a path-only HTTP request target.
    h.conn=sceHttpCreateConnection(h.tpl,u.host.c_str(),u.tls?"https":"http",u.port,0);
    if(h.conn>=0)h.req=sceHttpCreateRequest(h.conn,ORBIS_METHOD_GET,u.path.c_str(),0);
    if(h.req<0) {
        if(h.conn>=0) sceHttpDeleteConnection(h.conn);
        h.conn=sceHttpCreateConnectionWithURL(h.tpl,url.c_str(),false);
        if(h.conn<0)return failed("connection",h.conn);
        h.req=sceHttpCreateRequestWithURL(h.conn,ORBIS_METHOD_GET,url.c_str(),0);
        if(h.req<0)return failed("request",h.req);
    }
    sceHttpAddRequestHeader(h.req,"Accept","image/png, image/jpeg",0);
    sceHttpAddRequestHeader(h.req,"Accept-Encoding","identity",0);
    ActiveRequest active(h.req,abort);
    if(abort.load())return false;
    int32_t rc=sceHttpSendRequest(h.req,nullptr,0);
    if(rc<0)return failed("send",rc);
    int32_t status=0;
    if((rc=sceHttpGetStatusCode(h.req,&status))<0)return failed("status",rc);
    if(status!=200)return failed("response",status);
    int32_t kind=-1;
    size_t expected=0;
    const bool known=sceHttpGetResponseContentLength(h.req,&kind,&expected)>=0 &&
                     kind==ORBIS_HTTP_CONTENTLEN_EXIST;
    if(known && (!expected || expected>maxBytes))return failed("size",-1);
    const std::string head="HTTP/1.1 200 OK\r\n\r\n";
    raw.assign(head.begin(),head.end());
    uint8_t buffer[8192];
    auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(6);
    if(known)raw.reserve(head.size()+expected);
    while(!abort.load()){
        const auto received=raw.size()-head.size();
        if(known && received==expected)return true;
        if(std::chrono::steady_clock::now()>deadline)return failed("deadline",-1);
        const int32_t n=sceHttpReadData(h.req,buffer,sizeof(buffer));
        if(n<0)return failed("read",n);
        if(n==0)return !known && received>0;
        if(size_t(n)>sizeof(buffer) || size_t(n)>(known?expected:maxBytes)-received)
            return failed("size",n);
        raw.insert(raw.end(),buffer,buffer+n);
    }
    return false;
}

// A socket belongs to just one menu request. All waiting is bounded and
// cancellable. In particular no DNS name is replaced by an IP in TLS.
using Clock=std::chrono::steady_clock;
struct LogoSocket {
    int fd=-1;
    const std::atomic<bool>& stop;
    Clock::time_point deadline;
    LogoSocket(const std::atomic<bool>& cancel,int ms):stop(cancel),deadline(Clock::now()+std::chrono::milliseconds(ms)){}
    ~LogoSocket(){if(fd>=0)net::closeSocket(fd);}
    LogoSocket(const LogoSocket&)=delete;
    bool live() const {return !stop.load() && Clock::now()<deadline;}
    bool wait(short ev) const {
        while(live()) {
            pollfd item{fd,ev,0};
            int rc=::poll(&item,1,80);
            if(rc>0)return (item.revents&(ev|POLLERR|POLLHUP))!=0;
            if(rc<0 && errno!=EINTR)return false;
        }
        return false;
    }
    bool open(const Url& u) {
        if(!live())return false;
        sockaddr_in addr{};
        addr.sin_family=AF_INET;
        addr.sin_len=sizeof(addr);
        addr.sin_port=htons(u.port);
        addr.sin_addr.s_addr=platform::ps4::resolveIPv4(u.host);
        if(!addr.sin_addr.s_addr || !live())return false;
        fd=::socket(AF_INET,SOCK_STREAM,0);
        if(fd<0)return false;
        constexpr int noSigPipe=0x0800,nonBlocking=0x1200;
        const int one=1;
        (void)::setsockopt(fd,SOL_SOCKET,noSigPipe,&one,sizeof(one));
        if(::setsockopt(fd,SOL_SOCKET,nonBlocking,&one,sizeof(one))!=0 && !net::setNonBlocking(fd)){
            // Some kernels refuse both ways of changing the socket mode.
            timeval timeout{1,0};
            if(::setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&timeout,sizeof(timeout))!=0 ||
               ::setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&timeout,sizeof(timeout))!=0)return false;
        }
        if(!::connect(fd,reinterpret_cast<const sockaddr*>(&addr),sizeof(addr)))return true;
        if(!net::isInProgress(errno) && errno!=EALREADY && !net::isWouldBlock(errno))return false;
        if(!wait(POLLOUT))return false;
        int error=0;
        socklen_t len=sizeof(error);
        return ::getsockopt(fd,SOL_SOCKET,SO_ERROR,&error,&len)==0 && !error;
    }
    static int sendData(void* opaque,const unsigned char* p,size_t n) {
        auto& s=*static_cast<LogoSocket*>(opaque);
        if(!s.live())return MBEDTLS_ERR_SSL_TIMEOUT;
        auto count=::send(s.fd,p,n,0);
        if(count<0 && (net::isWouldBlock(errno)||errno==EINTR))return MBEDTLS_ERR_SSL_WANT_WRITE;
        return count>0?int(count):MBEDTLS_ERR_NET_SEND_FAILED;
    }
    static int readData(void* opaque,unsigned char* p,size_t n) {
        auto& s=*static_cast<LogoSocket*>(opaque);
        if(!s.live())return MBEDTLS_ERR_SSL_TIMEOUT;
        auto count=::recv(s.fd,p,n,0);
        if(count<0 && (net::isWouldBlock(errno)||errno==EINTR))return MBEDTLS_ERR_SSL_WANT_READ;
        return count>=0?int(count):MBEDTLS_ERR_NET_RECV_FAILED;
    }
    template<class F> int retry(F f) const {
        while(live()) {
            const int rc=f();
            if(rc!=MBEDTLS_ERR_SSL_WANT_READ && rc!=MBEDTLS_ERR_SSL_WANT_WRITE)return rc;
            if(!wait(rc==MBEDTLS_ERR_SSL_WANT_READ?POLLIN:POLLOUT))break;
        }
        return MBEDTLS_ERR_SSL_TIMEOUT;
    }
};

std::time_t parseLogoDate(const std::string& response) {
    const auto end=response.find("\r\n\r\n");
    if(end==std::string::npos || response.rfind("HTTP/1.",0)!=0)return 0;
    auto headers=response.substr(0,end);
    for(auto& ch:headers)ch=char(std::tolower(static_cast<unsigned char>(ch)));
    const auto tag=headers.find("\r\ndate:");
    if(tag==std::string::npos)return 0;
    int d=0,y=0,h=0,m=0,s=0;
    char mon[4]{}, zone[4]{};
    if(std::sscanf(headers.c_str()+tag+7," %*3[a-z], %2d %3[a-z] %4d %2d:%2d:%2d %3s",
             &d,mon,&y,&h,&m,&s,zone)!=7 || std::strcmp(zone,"gmt") || y<2026 || y>2099 ||
             h<0 || h>23 || m<0 || m>59 || s<0 || s>59)return 0;
    constexpr const char* months[]={"jan","feb","mar","apr","may","jun","jul","aug","sep","oct","nov","dec"};
    int i=0;
    while(i<12 && std::strcmp(months[i],mon))++i;
    const int length[]={31,28+int(y%4==0),31,30,31,30,31,31,30,31,30,31};
    if(i==12 || d<1 || d>length[i])return 0;
    int days=365*(y-1970)+(y-1969)/4+d-1;
    for(int j=0;j<i;++j)days+=length[j];
    return std::time_t(days)*86400+h*3600+m*60+s;
}

std::time_t networkSample(const Url& target,const std::atomic<bool>& stop) {
    LogoSocket sock(stop,2100);
    if(target.tls || !sock.open(target))return 0;
    const auto msg="GET "+target.path+" HTTP/1.1\r\nHost: "+target.host+
        "\r\nUser-Agent: WoWPS/3.0\r\nConnection: close\r\n\r\n";
    for(size_t pos=0;pos<msg.size();) {
        int n=sock.retry([&]{return sock.sendData(&sock,reinterpret_cast<const unsigned char*>(msg.data())+pos,msg.size()-pos);});
        if(n<=0)return 0;
        pos+=size_t(n);
    }
    std::string header;
    while(header.size()<8192 && sock.wait(POLLIN)) {
        unsigned char buf[1024];
        int n=sock.retry([&]{return sock.readData(&sock,buf,sizeof(buf));});
        if(n<=0)break;
        header.append(reinterpret_cast<const char*>(buf),size_t(n));
        if(header.find("\r\n\r\n")!=std::string::npos)return parseLogoDate(header);
    }
    return 0;
}

// An invalid RTC must not become the date used by the certificate verifier.
// The estimate is limited to this thread and never sets the console clock.
thread_local std::time_t clockBase=0;
thread_local int64_t clockAt=0;
int64_t clockSeconds(){return std::chrono::duration_cast<std::chrono::seconds>(Clock::now().time_since_epoch()).count();}
std::time_t verificationTime(std::time_t* dst) {
    std::time_t t=clockBase>0?clockBase+(clockSeconds()-clockAt):std::time(nullptr);
    if(dst)*dst=t;
    return t;
}
bool prepareClock(const std::atomic<bool>& stop){
    constexpr std::time_t floorUtc=1796256000; // December 2026 CA snapshot
    if(clockBase>0)return true;
    if(clockBase<0)return std::time(nullptr)>=floorUtc;
    std::time_t samples[3]{};
    int used=0;
    for(const char* source:{"http://www.msftconnecttest.com/connecttest.txt","http://www.google.com/generate_204","http://warcraft.wiki.gg/"}) {
        if(stop.load())return false;
        auto t=networkSample(parseUrl(source),stop);
        if(t<floorUtc)continue;
        for(int i=0;i<used;++i)if(std::abs(t-samples[i])<=300) {
            clockBase=std::max(t,samples[i]);
            clockAt=clockSeconds();
            LOG_INFO("[LOGO] Network time agreed for certificate validation");
            return true;
        }
        samples[used++]=t;
    }
    clockBase=-1;
    LOG_WARNING("[LOGO] No consistent network time. Using the RTC only if newer than the CA snapshot.");
    return std::time(nullptr)>=floorUtc;
}

struct TrustStore {
    mbedtls_x509_crt roots;
    bool ok;
    TrustStore(){
        mbedtls_x509_crt_init(&roots);
        ok=mbedtls_platform_set_time(verificationTime)==0 && psa_crypto_init()==PSA_SUCCESS &&
           mbedtls_x509_crt_parse(&roots,reinterpret_cast<const unsigned char*>(logoRoots),sizeof(logoRoots))>=0;
    }
    ~TrustStore(){mbedtls_x509_crt_free(&roots);}
};
struct TlsStream {
    mbedtls_ssl_context ssl;
    mbedtls_ssl_config cfg;
    TlsStream(){mbedtls_ssl_init(&ssl);mbedtls_ssl_config_init(&cfg);}
    ~TlsStream(){mbedtls_ssl_free(&ssl);mbedtls_ssl_config_free(&cfg);}
    bool start(LogoSocket& sock,const Url& u) {
        static TrustStore store;
        if(!store.ok || mbedtls_ssl_config_defaults(&cfg,MBEDTLS_SSL_IS_CLIENT,MBEDTLS_SSL_TRANSPORT_STREAM,MBEDTLS_SSL_PRESET_DEFAULT))return false;
        mbedtls_ssl_conf_authmode(&cfg,MBEDTLS_SSL_VERIFY_REQUIRED);
        mbedtls_ssl_conf_ca_chain(&cfg,&store.roots,nullptr);
        mbedtls_ssl_conf_rng(&cfg,[](void*,unsigned char* p,size_t n)->int{
            return n<=INT_MAX && RAND_bytes(p,int(n))==1?0:MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;
        },nullptr);
        if(mbedtls_ssl_setup(&ssl,&cfg)!=0 || mbedtls_ssl_set_hostname(&ssl,u.host.c_str()))return false;
        mbedtls_ssl_set_bio(&ssl,&sock,LogoSocket::sendData,LogoSocket::readData,nullptr);
        int rc=sock.retry([&]{return mbedtls_ssl_handshake(&ssl);});
        const auto verify=mbedtls_ssl_get_verify_result(&ssl);
        if(rc || verify) {
            if(!sock.stop.load())LOG_WARNING("[LOGO] TLS negotiation code=",rc," verification=",verify);
            return false;
        }
        return true;
    }
};
struct LogoConnection {
    LogoSocket sock;
    TlsStream tls;
    std::string host;
    uint16_t port;
    LogoConnection(const Url& u,const std::atomic<bool>& abort)
        :sock(abort,7000),host(u.host),port(u.port){}
};

bool dechunk(const uint8_t* p,size_t n,std::vector<uint8_t>& out);
bool readResponse(LogoConnection& conn,const Url& u,std::vector<uint8_t>& raw,size_t maxBytes,
                  bool persistent,bool& reusable) {
    auto& sock=conn.sock;
    auto& tls=conn.tls;
    reusable=false;
    std::string host=u.host;
    if(u.port!=(u.tls?443:80))host+=":"+std::to_string(u.port);
    const std::string req="GET "+u.path+" HTTP/1.1\r\nHost: "+host+
        "\r\nUser-Agent: WoWPS/3.0\r\nAccept: image/png, image/jpeg\r\nAccept-Encoding: identity\r\nConnection: "+(persistent?"keep-alive":"close")+"\r\n\r\n";
    for(size_t pos=0;pos<req.size();) {
        const auto* p=reinterpret_cast<const unsigned char*>(req.data())+pos;
        const auto len=req.size()-pos;
        int n=sock.retry([&]{return u.tls?mbedtls_ssl_write(&tls.ssl,p,len):sock.sendData(&sock,p,len);});
        if(n<=0)return false;
        pos+=size_t(n);
    }
    size_t bodyAt=0,complete=0;
    bool chunked=false;
    uint8_t buffer[8192];
    while(sock.live()) {
        int count=sock.retry([&]{return u.tls?mbedtls_ssl_read(&tls.ssl,buffer,sizeof(buffer)):sock.readData(&sock,buffer,sizeof(buffer));});
        if(count==MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY || count==0) {
            reusable=false;
            return bodyAt && !complete;
        }
        if(count<0 || size_t(count)>maxBytes+16384-raw.size())return false;
        raw.insert(raw.end(),buffer,buffer+count);
        if(!bodyAt && raw.size()>=4) {
            const auto from=raw.size()-size_t(count);
            const char* sep="\r\n\r\n";
            auto last=std::search(raw.begin()+(from>3?from-3:0),raw.end(),sep,sep+4);
            if(last==raw.end()) {
                if(raw.size()>16384)return false;
                continue;
            }
            bodyAt=size_t(last-raw.begin())+4;
            if(bodyAt>16384)return false;
            std::string head(raw.begin(),last);
            for(auto& ch:head)ch=char(std::tolower(static_cast<unsigned char>(ch)));
            const auto tag=head.find("\r\ncontent-length:");
            const bool encoded=head.find("\r\ntransfer-encoding:")!=std::string::npos;
            chunked=head.find("\r\ntransfer-encoding: chunked")!=std::string::npos;
            if(tag!=std::string::npos && encoded)return false;
            if(tag!=std::string::npos) {
                if(head.find("\r\ncontent-length:",tag+1)!=std::string::npos)return false;
                char* end=nullptr;
                auto n=std::strtoull(head.c_str()+tag+17,&end,10);
                if(end==head.c_str()+tag+17 || n>maxBytes || (*end!='\r' && *end!='\0'))return false;
                complete=bodyAt+size_t(n);
                reusable=persistent && head.rfind("http/1.1 200 ",0)==0 &&
                         head.find("close")==std::string::npos;
            } else if(persistent && !chunked) return false;
        }
        if(complete && raw.size()>=complete)return raw.size()==complete;
        if(chunked && raw.size()>=bodyAt+5 && std::memcmp(raw.data()+raw.size()-4,"\r\n\r\n",4)==0) {
            std::vector<uint8_t> decoded;
            if(dechunk(raw.data()+bodyAt,raw.size()-bodyAt,decoded))return true;
        }
    }
    return false;
}
bool fetchPs4Stream(const Url& u,std::vector<uint8_t>& raw,const std::atomic<bool>& abort,
                    size_t maxBytes,std::unique_ptr<LogoConnection>& idle) {
    if(u.tls && !prepareClock(abort))return false;
    auto conn=std::move(idle);
    if(!u.tls || (conn && (conn->host!=u.host || conn->port!=u.port)))conn.reset();
    for(unsigned attempt=0;attempt<2 && !abort.load();++attempt) {
        const bool persistent=u.tls && !attempt;
        if(!conn) {
            conn=std::make_unique<LogoConnection>(u,abort);
            if(!conn->sock.open(u) || (u.tls && !conn->tls.start(conn->sock,u)))return false;
        } else conn->sock.deadline=Clock::now()+std::chrono::seconds(7);
        bool reusable=false;
        raw.clear();
        if(readResponse(*conn,u,raw,maxBytes,persistent,reusable)) {
            if(reusable)idle=std::move(conn);
            return true;
        }
        // An idle socket can be closed by the peer between two logos.
        if(!persistent || !conn->sock.live())break;
        conn.reset();
    }
    return false;
}
#else

bool fetchOnce(const Url& u, std::vector<uint8_t>& raw, const std::atomic<bool>& abort, size_t maxBytes) {
    net::ensureInit();
    struct sockaddr_in addr{};
    socket_t fd = net::openResolvedSocket(u.host, u.port, addr);
    if (fd == INVALID_SOCK) return false;
    struct Guard { socket_t f; ~Guard() { net::closeSocket(f); } } guard{fd};
    if (::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
        if (!net::isInProgress(net::lastError())) return false;
        if (!waitFd(fd, true, abort, 8000)) return false;
        int err = 0; socklen_t l = sizeof(err);
        getsockopt(fd, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&err), &l);
        if (err != 0) return false;
    }
#if defined(WOWEE_HAVE_OPENSSL) && !defined(WOWEE_PS4)
    struct SslGuard { SSL_CTX* c = nullptr; SSL* s = nullptr;
        ~SslGuard() { if (s) SSL_free(s); if (c) SSL_CTX_free(c); } } sg;
    if (u.tls) {
        sg.c = SSL_CTX_new(TLS_client_method());
        if (!sg.c) return false;
        SSL_CTX_set_default_verify_paths(sg.c);
        SSL_CTX_set_verify(sg.c, SSL_VERIFY_PEER, nullptr);
        sg.s = SSL_new(sg.c);
        if (!sg.s) return false;
        SSL_set_fd(sg.s, static_cast<int>(fd));
        SSL_set_tlsext_host_name(sg.s, u.host.c_str());
        SSL_set1_host(sg.s, u.host.c_str());
        for (;;) {
            int r = SSL_connect(sg.s);
            if (r == 1) break;
            int e = SSL_get_error(sg.s, r);
            if (e == SSL_ERROR_WANT_READ) { if (!waitFd(fd, false, abort, 8000)) return false; }
            else if (e == SSL_ERROR_WANT_WRITE) { if (!waitFd(fd, true, abort, 8000)) return false; }
            else return false;
        }
        if (SSL_get_verify_result(sg.s) != X509_V_OK) return false;
    }
#else
    if (u.tls) return false;  // no TLS library in this build: placeholder stays
#endif
    std::string req = "GET " + u.path + " HTTP/1.1\r\nHost: " + u.host +
                      "\r\nUser-Agent: wowps\r\nAccept: image/*\r\nConnection: close\r\n\r\n";
    size_t sent = 0;
    while (sent < req.size()) {
#if defined(WOWEE_HAVE_OPENSSL) && !defined(WOWEE_PS4)
        if (u.tls) {
            int w = SSL_write(sg.s, req.data() + sent, static_cast<int>(req.size() - sent));
            if (w > 0) { sent += static_cast<size_t>(w); continue; }
            int e = SSL_get_error(sg.s, w);
            if (e == SSL_ERROR_WANT_READ) { if (!waitFd(fd, false, abort, 8000)) return false; continue; }
            if (e == SSL_ERROR_WANT_WRITE) { if (!waitFd(fd, true, abort, 8000)) return false; continue; }
            return false;
        }
#endif
        if (!waitFd(fd, true, abort, 8000)) return false;
        ssize_t n = net::portableSend(fd, reinterpret_cast<const uint8_t*>(req.data()) + sent, req.size() - sent);
        if (n <= 0) { if (n < 0 && net::isWouldBlock(net::lastError())) continue; return false; }
        sent += static_cast<size_t>(n);
    }
    uint8_t buf[8192];
    for (;;) {
#if defined(WOWEE_HAVE_OPENSSL) && !defined(WOWEE_PS4)
        if (u.tls) {
            if (abort.load()) return false;
            int r = SSL_read(sg.s, buf, sizeof(buf));
            if (r > 0) {
                raw.insert(raw.end(), buf, buf + r);
                if (raw.size() > maxBytes + 16384) return false;
                continue;
            }
            int e = SSL_get_error(sg.s, r);
            if (e == SSL_ERROR_WANT_READ) { if (!waitFd(fd, false, abort, 15000)) return false; continue; }
            if (e == SSL_ERROR_WANT_WRITE) { if (!waitFd(fd, true, abort, 15000)) return false; continue; }
            // clean close or peer closed without close_notify: end of body (Connection: close)
            return e == SSL_ERROR_ZERO_RETURN || e == SSL_ERROR_SYSCALL || e == SSL_ERROR_SSL;
        }
#endif
        if (!waitFd(fd, false, abort, 15000)) return false;
        ssize_t n = net::portableRecv(fd, buf, sizeof(buf));
        if (n == 0) return true;  // Connection: close -> end of body
        if (n < 0) { if (net::isWouldBlock(net::lastError())) continue; return false; }
        raw.insert(raw.end(), buf, buf + n);
        if (raw.size() > maxBytes + 16384) return false;
    }
}

#endif

std::string lower(std::string s) { for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; }

bool dechunk(const uint8_t* p, size_t n, std::vector<uint8_t>& out) {
    size_t i = 0;
    while (i < n) {
        size_t eol = i;
        while (eol + 1 < n && !(p[eol] == '\r' && p[eol + 1] == '\n')) ++eol;
        if (eol + 1 >= n) return false;
        size_t len=0, digits=0;
        for(size_t k=i;k<eol && p[k]!=';';++k) {
            const int c=std::tolower(p[k]);
            const int digit=(c>='0' && c<='9')?c-'0':(c>='a' && c<='f')?10+c-'a':-1;
            if(digit<0 || len>(size_t(-1)-size_t(digit))/16)return false;
            len=len*16+size_t(digit);
            ++digits;
        }
        if(!digits)return false;
        i=eol+2;
        if(n-i<2 || len>n-i-2 || p[i+len]!='\r' || p[i+len+1]!='\n')return false;
        if(len==0)return true;
        out.insert(out.end(), p + i, p + i + len);
        i += len + 2;
    }
    return false;
}

}  // namespace

void cancelHttpGet(std::atomic<bool>& abort) {
    abort.store(true);
#ifdef WOWEE_PS4
    // The worker unregisters before deleting the request handle.
    std::lock_guard<std::mutex> guard(running.lock);
    if(running.cancel==&abort && running.request>=0) sceHttpAbortRequest(running.request);
#endif
}

bool httpGet(const std::string& url, std::vector<uint8_t>& body,
             const std::atomic<bool>& abort, size_t maxBytes) {
    return HttpSession(abort).get(url,body,maxBytes);
}

struct HttpSession::State {
#ifdef WOWEE_PS4
    std::unique_ptr<LogoConnection> idle;
#endif
};
HttpSession::HttpSession(const std::atomic<bool>& stop):state_(std::make_unique<State>()),abort(stop){}
HttpSession::~HttpSession()=default;

bool HttpSession::get(const std::string& url,std::vector<uint8_t>& body,size_t maxBytes) {
    body.clear();
    if(abort.load() || !maxBytes || maxBytes>size_t(-1)-16384)return false;
    std::string cur = url;
    for (int hop = 0; hop < 4; ++hop) {
        Url u = parseUrl(cur);
        if (abort.load() || !u.ok) return false;
        std::vector<uint8_t> raw;
#if defined(WOWEE_PS4)
        if(!fetchPs4Stream(u,raw,abort,maxBytes,state_->idle)) {
            // A fallback is allowed only on the original protocol.
            raw.clear();
            if(abort.load() || !fetchPs4Native(u,cur,raw,abort,maxBytes))return false;
        }
#else
        if (!fetchOnce(u, raw, abort, maxBytes)) return false;
#endif
        if(abort.load())return false;
        const char* crlf2 = "\r\n\r\n";
        auto it = std::search(raw.begin(), raw.end(), crlf2, crlf2 + 4);
        if (it == raw.end()) return false;
        std::string head(raw.begin(), it);
        size_t bodyStart = static_cast<size_t>(it - raw.begin()) + 4;
        int status = head.size() > 12 ? std::atoi(head.c_str() + 9) : 0;
        std::string lh = lower(head);
        if (status >= 300 && status < 400) {
            size_t p = lh.find("\r\nlocation:");
            if (p == std::string::npos) return false;
            size_t s = p + 11, e = head.find("\r\n", s);
            std::string loc = head.substr(s, e == std::string::npos ? e : e - s);
            while (!loc.empty() && loc.front() == ' ') loc.erase(loc.begin());
            if(loc.empty())return false;
            if(loc[0]=='/') {
                const std::string scheme=u.tls?"https:":"http:";
                if(loc.size()>1 && loc[1]=='/')loc=scheme+loc;
                else loc=cur.substr(0,cur.find('/',scheme.size()+2))+loc;
            }
            if(u.tls && loc.rfind("https://",0)!=0)return false;
            cur=loc;
            continue;
        }
        if (status != 200) { LOG_WARNING("[LOGO] HTTP response=",status); return false; }
        if (lh.find("transfer-encoding: chunked") != std::string::npos)
        {
            if(dechunk(raw.data()+bodyStart,raw.size()-bodyStart,body) && !body.empty() && body.size()<=maxBytes)return true;
            body.clear();
            return false;
        }
        if(raw.size()<=bodyStart || raw.size()-bodyStart>maxBytes)return false;
        auto length=lh.find("\r\ncontent-length:");
        if(length!=std::string::npos) {
            char* end=nullptr;
            auto count=std::strtoull(lh.c_str()+length+17,&end,10);
            if(!end || (*end!='\r' && *end!='\0') || count!=raw.size()-bodyStart)return false;
        }
        body.assign(raw.begin() + static_cast<ptrdiff_t>(bodyStart), raw.end());
        return body.size() <= maxBytes;
    }
    return false;
}

}  // namespace wowee::network
