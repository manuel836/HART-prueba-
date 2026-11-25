// json_mini.cpp — ver json_mini.h
#include "json_mini.h"
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace sim {

void JsonPlano::espacios_() {
  while (p_ < fin_ && std::isspace((unsigned char)*p_)) p_++;
}

bool JsonPlano::cadena_(std::string& out) {
  if (p_ >= fin_ || *p_ != '"') { err_ = "se esperaba una cadena"; return false; }
  p_++;
  out.clear();
  while (p_ < fin_ && *p_ != '"') {
    char c = *p_++;
    if (c == '\\' && p_ < fin_) {
      char e = *p_++;
      switch (e) {
        case 'n': out += '\n'; break;
        case 't': out += '\t'; break;
        case 'r': out += '\r'; break;
        case 'u':   // solo ASCII; lo demás se reemplaza por '?'
          if (fin_ - p_ >= 4) {
            unsigned cp = (unsigned)std::strtoul(std::string(p_, 4).c_str(), nullptr, 16);
            out += cp < 128 ? (char)cp : '?';
            p_ += 4;
          }
          break;
        default: out += e; break;
      }
    } else {
      out += c;
    }
  }
  if (p_ >= fin_) { err_ = "cadena sin cerrar"; return false; }
  p_++;
  return true;
}

bool JsonPlano::valor_(const std::string& clave) {
  espacios_();
  if (p_ >= fin_) { err_ = "fin inesperado"; return false; }
  char c = *p_;
  if (c == '{') {
    p_++;
    espacios_();
    if (p_ < fin_ && *p_ == '}') { p_++; return true; }
    while (true) {
      espacios_();
      std::string k;
      if (!cadena_(k)) return false;
      espacios_();
      if (p_ >= fin_ || *p_ != ':') { err_ = "falta ':' despues de \"" + k + "\""; return false; }
      p_++;
      if (!valor_(clave.empty() ? k : clave + "." + k)) return false;
      espacios_();
      if (p_ < fin_ && *p_ == ',') { p_++; continue; }
      if (p_ < fin_ && *p_ == '}') { p_++; return true; }
      err_ = "falta ',' o '}'";
      return false;
    }
  }
  if (c == '[') {
    p_++;
    int n = 0;
    espacios_();
    if (p_ < fin_ && *p_ == ']') { p_++; v_[clave + ".#"] = "0"; return true; }
    while (true) {
      if (!valor_(clave + "." + std::to_string(n))) return false;
      n++;
      espacios_();
      if (p_ < fin_ && *p_ == ',') { p_++; continue; }
      if (p_ < fin_ && *p_ == ']') { p_++; v_[clave + ".#"] = std::to_string(n); return true; }
      err_ = "falta ',' o ']'";
      return false;
    }
  }
  if (c == '"') {
    std::string s;
    if (!cadena_(s)) return false;
    v_[clave] = s;
    return true;
  }
  const char* ini = p_;
  while (p_ < fin_ && (std::isalnum((unsigned char)*p_) || *p_ == '.' || *p_ == '-' || *p_ == '+')) p_++;
  if (p_ == ini) { err_ = std::string("caracter inesperado '") + c + "'"; return false; }
  v_[clave] = std::string(ini, p_);
  return true;
}

bool JsonPlano::parse(const std::string& texto, std::string& error) {
  v_.clear();
  p_ = texto.data();
  fin_ = texto.data() + texto.size();
  err_.clear();
  bool ok = valor_("");
  if (ok) {
    espacios_();
    if (p_ != fin_) { ok = false; err_ = "sobra texto al final"; }
  }
  if (!ok) {
    int linea = 1;
    for (const char* q = texto.data(); q < p_ && q < fin_; q++) if (*q == '\n') linea++;
    error = err_ + " (linea " + std::to_string(linea) + ")";
  }
  return ok;
}

bool JsonPlano::cargar(const std::string& ruta, std::string& error) {
  std::ifstream f(ruta);
  if (!f) { error = "no se pudo abrir " + ruta; return false; }
  std::stringstream ss;
  ss << f.rdbuf();
  if (!parse(ss.str(), error)) { error = ruta + ": " + error; return false; }
  return true;
}

double JsonPlano::num(const std::string& clave, double def) const {
  auto it = v_.find(clave);
  if (it == v_.end()) return def;
  char* end = nullptr;
  double d = std::strtod(it->second.c_str(), &end);
  return (end && *end == '\0') ? d : def;
}

bool JsonPlano::booleano(const std::string& clave, bool def) const {
  auto it = v_.find(clave);
  if (it == v_.end()) return def;
  if (it->second == "true") return true;
  if (it->second == "false") return false;
  return def;
}

std::string JsonPlano::texto(const std::string& clave, const std::string& def) const {
  auto it = v_.find(clave);
  return it == v_.end() ? def : it->second;
}

std::string json_escapar(const std::string& s) {
  std::string o;
  for (char c : s) {
    if (c == '"' || c == '\\') { o += '\\'; o += c; }
    else if (c == '\n') o += "\\n";
    else o += c;
  }
  return o;
}

}  // namespace sim
