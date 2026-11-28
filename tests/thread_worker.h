// thread_worker.h — hal::Worker en la PC (pruebas y placa virtual): un std::thread que corre
// SOLO cuando la App le da el turno. Un turno a la vez: resume() espera a que el trabajador
// llame a yield() o termine, así que el resultado no depende del sistema operativo.
#pragma once
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>
#include "../firmware/hart_diy/src/hal/worker.h"

class ThreadWorker : public hal::Worker {
public:
  ~ThreadWorker() override {
    // El dueño debió terminar la función (resume() hasta !running()). Si no, el hilo queda
    // dormido en yield() para siempre: se suelta en vez de colgar el programa.
    if (running_) th_.detach();
    else if (th_.joinable()) th_.join();
  }

  bool start(Fn fn, void* ctx) override {
    if (running_) return false;
    if (th_.joinable()) th_.join();
    fn_ = fn;
    ctx_ = ctx;
    worker_turn_ = false;
    running_ = true;
    th_ = std::thread([this] {
      {
        std::unique_lock<std::mutex> lk(mx_);
        cv_.wait(lk, [this] { return worker_turn_; });
      }
      fn_(ctx_);
      std::lock_guard<std::mutex> lk(mx_);
      running_ = false;
      worker_turn_ = false;
      cv_.notify_all();
    });
    return true;
  }

  bool running() const override { return running_; }

  void resume() override {
    if (!running_) return;
    std::unique_lock<std::mutex> lk(mx_);
    worker_turn_ = true;
    cv_.notify_all();
    cv_.wait(lk, [this] { return !worker_turn_; });
    resumes_++;
  }

  void yield() override {
    std::unique_lock<std::mutex> lk(mx_);
    worker_turn_ = false;
    cv_.notify_all();
    cv_.wait(lk, [this] { return worker_turn_; });
  }

  long resumes() const { return resumes_; }

private:
  std::thread th_;
  std::mutex mx_;
  std::condition_variable cv_;
  bool worker_turn_ = false;
  std::atomic<bool> running_{false};
  Fn fn_ = nullptr;
  void* ctx_ = nullptr;
  long resumes_ = 0;
};
