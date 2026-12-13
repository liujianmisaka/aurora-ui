#include <windows.h>
#include <tlhelp32.h>
#include <psapi.h>
#include <cstdio>

import std;
#ifdef WITH_PAGES
import aurora;
import device_refresh;
import device_panel;
import device_fleet;
#else
import aurora.network;
#endif

namespace {
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;
namespace ui = aurora;

void check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}

void progress() {
#ifdef WITH_PAGES
    (void)ui::Application::instance()->processEvents();
#endif
    std::this_thread::sleep_for(2ms);
}

template<class Test>
void until(Test ready) {
    const auto deadline = Clock::now()+8s;
    while (!ready()) {
        check(Clock::now()<deadline, "progress timeout");
        progress();
    }
}

struct Trial {
    std::string mode;
    int port, unit, cycles;
    unsigned started{}, completed{}, callbacks{}, cancelled{};
    unsigned subscriptions{};
    std::vector<std::weak_ptr<ui::HttpRequestHandle>> handles;
    std::vector<double> latency;
    DWORD owner = ::GetCurrentThreadId();

    // Sampling the process thread list is intrusive. Enable only in a separate pass.
    std::ofstream events;

    void event(const char* stage) {
        if (!events.is_open()) return;
        auto process = ::GetCurrentProcess();
        DWORD count{};
        PROCESS_MEMORY_COUNTERS_EX mem{};
        check(::GetProcessHandleCount(process, &count) &&
              ::K32GetProcessMemoryInfo(process, reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&mem),
                                        sizeof(mem)), "process counters");
        auto snapshot = ::CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        check(snapshot != INVALID_HANDLE_VALUE, "thread snapshot");
        THREADENTRY32 row{};
        row.dwSize = sizeof(row);
        unsigned threads = 0;
        if (::Thread32First(snapshot, &row)) {
            do {
                if (row.th32OwnerProcessID == ::GetCurrentProcessId()) ++threads;
            } while (::Thread32Next(snapshot, &row));
        }
        ::CloseHandle(snapshot);
        check(threads > 0, "count threads");
        events << std::format("{},{},{},{},{},{},{}\n", started, stage, mem.PrivateUsage, threads, count,
                              ::GetGuiResources(process, GR_GDIOBJECTS), ::GetGuiResources(process, GR_USEROBJECTS));
    }

    ui::HttpRequest request(std::string path) const {
        ui::HttpRequest req;
        int target = port;
        if (!target) {
            std::cin >> target;
            check(target > 0 && target <= 65535, "port feed");
        }
        req.url = std::format("http://127.0.0.1:{}{}", target, path);
        req.proxy = "direct";
        req.timeout_ms = 5000;
        req.follow_redirects = false;
        return req;
    }

    template<class Step>
    int run(Step step) {
        // Exclude the measurement array's own growth from idle comparisons.
        latency.reserve(3ull * unit * (cycles + 1ull));
        const auto begin = Clock::now();
        std::puts("second,phase,cycle,started,finished,callbacks,cancelled,live,subscriptions,elapsed_ms");
        const int duration = unit*(1+2*cycles);
        for (int i=0;i<duration;++i) {
            const bool warm = i<unit;
            const bool work = warm || (i/unit)%2==1;
            if (work) {
                for (int n=0;n<3;++n) {
                    auto start=Clock::now();
                    step(n);
                    event("finished");
                    latency.push_back(std::chrono::duration<double,std::milli>(Clock::now()-start).count());
                }
            }
            auto next=begin+std::chrono::seconds(i+1);
            while (Clock::now()<next) progress();
            std::erase_if(handles, [](auto& w){return w.expired();});
            check(started==completed && !subscriptions,"retained jobs or links");
            if (work || (i+1)%30==0 || (i+1)%unit==0) {
                std::println("{},{},{},{},{},{},{},{},{},{}", i+1, warm?"warm":(work?"load":"idle"),
                    (i/unit+1)/2,started,completed,callbacks,cancelled,handles.size(),subscriptions,
                    std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-begin).count());
                std::fflush(stdout);
            }
            if (!work && (i+1)%unit==0) check(handles.empty(),"retained handle");
        }
        std::sort(latency.begin(),latency.end());
        std::println("verified {} n={} p50_ms={:.4f} p95_ms={:.4f}",mode,started,
                     latency[latency.size()/2],latency[latency.size()*95/100]);
        return 0;
    }

#ifdef WITH_PAGES
    devices::LoadJob start(std::string path) {
        ++started;
        if (mode.starts_with("manual")) {
            event("started");
            std::string body = path.starts_with("/alerts/") ? "2\nid72,high,Overload" : "72";
            return {[body]{return std::optional<std::string>{body};}, {}};
        }
        auto h=ui::HttpClient::sendAsync(request(path));
        handles.emplace_back(h);
        event("started");
        h->completed.connect([this](const auto&){
            check(owner==::GetCurrentThreadId(),"thread");
            ++callbacks;
        });
        return {[h]() -> std::optional<std::string> {
            auto result=h->result();
            if (!result) return {};
            check(*result && (*result)->ok(),"bad response");
            return (*result)->body;
        },[h]{h->cancel();}};
    }

    int pages() {
        ui::Application app("Request lab");
        app.setQuitOnLastWindowClosed(false);
        devices::ReadQueue queue;
        return devices::withPanel(queue, [&](std::string_view id){return start("/load/"+std::string(id));},
            [&](const devices::AlertQuery& q){
                return start(std::format("/alerts/{}?severity={}&page={}", q.device, q.high?"high":"all", q.page));
            },
            [&](devices::DevicePanel& panel){
                auto& v=panel;
                return run([&](int n){
                    v.table.setCurrentRow(0);
                    const bool alerts = (mode=="dual" || mode=="manual-dual") && n!=0;
                    if (alerts) {
                        auto& a = v.alerts;
                        if (n==1) a.open.clicked.emit();
                        else (mode=="manual-dual" ? a.next : a.reload).clicked.emit();
                    } else v.reload.clicked.emit();
                    if ((n==1 && mode=="manual") || (n==0 && mode=="manual-dual" && started>1)) {
                        v.cancel.clicked.emit();
                        ++cancelled;
                    }
                    until([&]{return !v.refresh.inFlight() && !v.alerts.loading();});
                    check(v.fleet->at(0).fields->value("load")=="72" && !v.refresh.loading(),"detail");
                    if (!mode.starts_with("manual")) until([&]{return callbacks==started;});
                    if (alerts) {
                        check(v.alerts.table.itemModel()->rowKey(0)=="id72","alert");
                        if (mode=="manual-dual" && n==2)
                            check(v.alerts.status.text().contains("Page 2/2"), "manual paging");
                    }
                    ++completed;
                    if (n==2) {
                        check(!v.window.renderToImage().isNull(),"render");
                        if (alerts) v.alerts.close.clicked.emit();
                        v.table.setCurrentRow(-1);
                        subscriptions=0;
                        for (int i=0;i<v.fleet->rowCount();++i) {
                            const auto& f=*v.fleet->at(i).fields;
                            subscriptions+=static_cast<unsigned>(f.bindingCount()+f.validationFailed.size()+f.changed.size()-1);
                        }
                    }
                });
            });
    }
#else
    int client() {
        return run([&](int){
            ++started;
            auto req=request("/load/ac-1");
            // One persistent sending thread, one outstanding operation in both modes.
            auto result=[&]{
                if (mode=="sync") {
                    event("started");
                    return ui::HttpClient::send(req);
                }
                auto h=ui::HttpClient::sendAsync(req);
                handles.emplace_back(h);
                event("started");
                return h->wait();
            }();
            check(result && result->ok() && result->body=="72","network");
            ++completed;
        });
    }
#endif
};
}

int main(int argc,char** argv) {
    if (argc!=5 && argc!=6) return 2;
    try {
        Trial test{argv[1],std::stoi(argv[2]),std::stoi(argv[3]),std::stoi(argv[4])};
        if (argc==6) {
            test.events.open(argv[5]);
            check(test.events.is_open(), "events file");
            test.events << "work,stage,bytes,threads,handles,gdi,user\n";
        }
        if (test.unit<1 || test.cycles<1 || test.port<0 || test.port>65535) return 2;
#ifdef WITH_PAGES
        return test.pages();
#else
        return test.client();
#endif
    } catch(const std::exception& e) {
        std::println("FAILED {}",e.what());
        return 1;
    }
}
