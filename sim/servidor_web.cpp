// servidor_web.cpp — ver servidor_web.h
#include "servidor_web.h"
#include <chrono>
#include <thread>
#include "third_party/cpp-httplib/httplib.h"
#ifndef _WIN32
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#endif

namespace sim {

struct ServidorWeb::Impl {
  httplib::Server svr;
  std::thread hilo;
  Manejador manejar;
};

ServidorWeb::ServidorWeb() : impl_(new Impl()) {}
ServidorWeb::~ServidorWeb() { detener(); }

static void atender(const ServidorWeb::Manejador& m, const httplib::Request& rq, httplib::Response& rs) {
  PeticionWeb p;
  p.metodo = rq.method;
  p.ruta = rq.path;
  size_t q = rq.target.find('?');
  if (q != std::string::npos) p.consulta = rq.target.substr(q + 1);
  p.cuerpo = rq.body;
  RespuestaWeb r;
  m(p, r);
  rs.status = r.status;
  rs.set_header("Cache-Control", "no-store");
  if (!r.archivo.empty()) rs.set_header("Content-Disposition", "attachment; filename=\"" + r.archivo + "\"");
  if (!r.permitir.empty()) rs.set_header("Allow", r.permitir);
  rs.set_content(r.cuerpo, r.tipo);
}

bool ServidorWeb::iniciar(const std::string& host, int puerto, Manejador m, std::string& err) {
  Impl& s = *impl_;
  s.manejar = std::move(m);
  auto h = [this](const httplib::Request& rq, httplib::Response& rs) { atender(impl_->manejar, rq, rs); };
  s.svr.Get(".*", h);
  s.svr.Post(".*", h);
  // Otros métodos: la Api contesta 405 con la lista de los permitidos
  s.svr.Put(".*", h);
  s.svr.Delete(".*", h);
  s.svr.set_keep_alive_max_count(100);
  s.svr.set_read_timeout(5, 0);
  s.svr.set_write_timeout(5, 0);
  if (!s.svr.bind_to_port(host, puerto)) {
    err = "no se pudo abrir el puerto " + std::to_string(puerto) + " en " + host +
          " (esta ocupado? prueba otro con --web <puerto>)";
    return false;
  }
  s.hilo = std::thread([&s]() { s.svr.listen_after_bind(); });
  for (int i = 0; i < 200 && !s.svr.is_running(); i++) std::this_thread::sleep_for(std::chrono::milliseconds(5));
  return true;
}

void ServidorWeb::detener() {
  if (!impl_) return;
  if (impl_->svr.is_running()) impl_->svr.stop();
  if (impl_->hilo.joinable()) impl_->hilo.join();
}

std::vector<std::string> direcciones_lan() {
  std::vector<std::string> v;
#ifndef _WIN32
  struct ifaddrs* lista = nullptr;
  if (getifaddrs(&lista) != 0) return v;
  for (struct ifaddrs* i = lista; i; i = i->ifa_next) {
    if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET) continue;
    if (i->ifa_flags & IFF_LOOPBACK) continue;
    char b[INET_ADDRSTRLEN];
    const struct sockaddr_in* a = reinterpret_cast<const struct sockaddr_in*>(i->ifa_addr);
    if (inet_ntop(AF_INET, &a->sin_addr, b, sizeof b)) v.push_back(b);
  }
  freeifaddrs(lista);
#endif
  return v;
}

}  // namespace sim
