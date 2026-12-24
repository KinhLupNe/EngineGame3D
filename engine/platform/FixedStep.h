/**
 * @file FixedStep.h
 * @brief chia thời gian thật thành các bước logic đều nhau
 * @detail máy nhanh hay chậm thì game vẫn trôi cùng một tốc độ
 */
#ifndef FIXED_STEP_H
#define FIXED_STEP_H

class FixedStep {
private:
  double stepSeconds;
  int maxSteps;
  double accumulated = 0.0;

public:
  // maxSteps: số bước tối đa mỗi lần. Để cao thì lúc máy đuối nó càng phải tính dồn, càng đuối hơn. Khựng lâu hơn thế thì bỏ phần dư,
  // game đứng lại một chút chứ không chạy vùn vụt để đuổi theo.
  explicit FixedStep(double stepsPerSecond, int maxSteps = 3)
    : stepSeconds(1.0 / stepsPerSecond), maxSteps(maxSteps) {
  }

  // cho biết vừa trôi qua bao nhiêu giây, trả về số bước logic cần chạy
  int advance(double elapsedSeconds) {
    accumulated += elapsedSeconds;
    if (accumulated >= stepSeconds * (maxSteps + 1)) {
      accumulated = 0.0;
      return maxSteps;
    }
    int steps = 0;
    while (accumulated >= stepSeconds) {
      accumulated -= stepSeconds;
      steps++;
    }
    return steps;
  }
};
#endif
