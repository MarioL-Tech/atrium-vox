// Route selection only. No listener, request parsing, browser or POST.
#include <fstream>
#include <iterator>

namespace assets {
constexpr int HTTP_GET=1,HTTP_POST=2;
struct httpd_uri_t {
    const char* uri;
    int method;
    Server::Handler handler;
    void* user_ctx;
};
struct Table {
    std::map<std::pair<std::string,int>,httpd_uri_t> routes;
    int httpd_register_uri_handler(Table* table,httpd_uri_t* uri) {
        assert(table==this && uri->uri && uri->handler);
        assert(routes.emplace(std::make_pair(uri->uri,uri->method),*uri).second);
        return ESP_OK;
    }
    int httpd_start(Table**,int*) { return ESP_OK; }
    void portal() {
        Table* server=this;
        int config=0;
        #include "portal-routes.inc"
        assert(ready);
    }
    void lan() {
        Table* server=this;
        auto get=form,post=receive;
        #include "lan-routes.inc"
            return;
        }
        assert(false);
    }
    httpd_req_t fetch(const char* path,bool forced=false) {
        // For a miss, separately probe form() with the raw URI. This does
        // not predict SDK dispatch, URI normalization or an HTTP error code.
        const auto& route=routes.at({forced ? "/" : path,HTTP_GET});
        assert(route.handler==form);
        httpd_req_t req{path,route.user_ctx};
        assert(route.handler(&req)==ESP_OK && req.replies==1 && req.status=="200");
        assert(req.headers.at("Cache-Control")=="no-store" &&
               req.headers.at("X-Content-Type-Options")=="nosniff" &&
               req.headers.at("Content-Security-Policy")==
               "default-src 'none'; style-src 'unsafe-inline'; script-src 'self'; connect-src 'self'; "
               "form-action 'self'; frame-ancestors 'none'; base-uri 'none'");
        assert(!req.headers.count("Location"));
        return req;
    }
};

std::string read(const char* path) {
    std::ifstream in(path,std::ios::binary);
    assert(in.good());
    return {std::istreambuf_iterator<char>(in),{}};
}

void check(const char* pairedPath) {
#ifndef VOX_RECOVERY_REVIEW
    // Stand in for the ordinary embedded symbols, independent of the oracle.
    static const auto html=read("studio.html"),js=read("studio.js");
    studio=html.c_str();
    script=js.c_str();
#endif
    const auto expected=read(review ? "review.html" : "studio.html");
    const auto expectedScript=read(review ? "recovery_studio/studio.js" : "studio.js");
    const std::string match=review ? pairedPath : "/studio.js";
    const std::string other=review ? "/studio.js" : pairedPath;
    assert(match!=other);
    for (bool remote:{true,false}) {
        editing=!remote;
        Table table;
        if (remote) table.lan(); else table.portal();
        assert(table.routes.size()==(remote ? 8 : 4));
        for (const auto& entry:table.routes) {
            assert(entry.second.user_ctx==(remote ? &table : nullptr));
            assert(entry.second.handler==(entry.first.second==HTTP_GET ? form : receive));
        }
        auto shell=table.fetch("/");
        assert(shell.type=="text/html" && shell.body==expected);
        assert(shell.body.find("<script src=\""+match+"\"></script>")!=std::string::npos);
        auto scriptReply=table.fetch(match.c_str());
        assert(scriptReply.type=="application/javascript" && scriptReply.body==expectedScript);
        for (const auto& missing:{other,other+"?x=1",match+"?x=1",match+".old"}) {
            assert(!table.routes.count({missing,HTTP_GET}));
            auto direct=table.fetch(missing.c_str(),true);
            assert(direct.type=="text/html" && direct.body==expected);
        }
    }
    editing=false;
    Table setup;
    setup.portal();
    assert(setup.routes.size()==2 && setup.routes.count({"/join",HTTP_POST}));
    assert(setup.fetch("/").body==page);
    assert(!localServer.auth && !localServer.posts);
    std::printf("PASS: %s LAN and temporary Studio exact pair, crossed paths unavailable, Setup separate\n",
                review ? "recovery" : "ordinary");
}
}
