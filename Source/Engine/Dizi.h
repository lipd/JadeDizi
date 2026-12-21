#pragma once
#include <memory>
#include "Controls.h"
namespace jade {
// One monophonic player. Use one instance per independent part.
// Call prepare on the control thread. All other methods run on one audio thread.
class Dizi {
  public:
    Dizi();
    ~Dizi();
    Dizi(const Dizi&) = delete;
    Dizi& operator=(const Dizi&) = delete;
    void prepare(double sampleRate);
    void reset();
    void setParameter(int index, float value);
    float getParameter(int index) const;
    // Raw controller override or -1 if the stored parameter is active.
    float controller(int index) const;
    void midi(int status, int data1, int data2);
    void render(float* left, float* right, int frames);
    int soundingNote() const;
    int soundingArt() const;
    float fingerPitch() const;
    float airflow() const;
    Playing performance() const;
    PlayingDetail detail() const;

  private:
    struct Model;
    std::unique_ptr<Model> p;
};
} // namespace jade
