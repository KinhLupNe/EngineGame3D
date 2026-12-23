#ifndef AMBIENTLIGHT_H
#define AMBIENTLIGHT_H
#include "engine/render/Light.h"

class AmbientLight : public Light {
private:
    Vec3 k; // hê số ambient, thường là 0.1f
    Vec3 ground; // hệ số cho mặt úp xuống đất, trời thì sáng hơn đất
public:
    AmbientLight() = default;

    ~AmbientLight() override = default;

    AmbientLight(const float &intensity,
                 const Vec3 &color,
                 const Vec3 &k);

    // k cho mặt ngửa lên trời, ground cho mặt úp xuống, mặt đứng thì ở giữa.
    // Nhờ vậy vật nằm trong bóng vẫn có mặt sáng mặt tối.
    AmbientLight(const Vec3 &k, const Vec3 &ground);

    Vec3 getRadianceFor(const Vec3 &normal) const;

    // ánh sáng môi trường chiếu mọi hướng, méo dùng tới
    Vec3 getDirection(const Vec3 &point) const override;

    // thông lượng ánh sáng tại điểm cần chiếu sáng là hằng số, khoảng 0.1 là ổn;
    Vec3 getRadiance(const Vec3 &point) const override;

    //  ánh sáng môi trường, méo dùng tới thằng này
    float getDistance(const Vec3 &point) const override;

    //----------getter, setter-------------------
    Vec3 &get_k() {
        return k;
    }

    void set_k(const Vec3 &k) {
        this->k = k;
        ground = k;
    }
};
#endif
