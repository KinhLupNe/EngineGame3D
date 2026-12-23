#include "engine/anim/AnimatedModel.h"
#include "engine/platform/Parallel.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

static Vec3 mixVec(const Vec3 &a, const Vec3 &b, float t) { return a + (b - a) * t; }

static Pose mixPose(const Pose &a, const Pose &b, float t) {
  return {mixVec(a.move, b.move, t), Quat::mix(a.turn, b.turn, t), mixVec(a.scale, b.scale, t)};
}

static Mat4 matrixOf(const Pose &pose) {
  const Vec3 x = pose.turn.rotate(Vec3(pose.scale.x, 0, 0));
  const Vec3 y = pose.turn.rotate(Vec3(0, pose.scale.y, 0));
  const Vec3 z = pose.turn.rotate(Vec3(0, 0, pose.scale.z));
  float m[4][4] = {{x.x, y.x, z.x, pose.move.x}, {x.y, y.y, z.y, pose.move.y},
                   {x.z, y.z, z.z, pose.move.z}, {0, 0, 0, 1}};
  return Mat4(m);
}

AnimatedModel::AnimatedModel(std::shared_ptr<const ModelFile> source) : file(std::move(source)) {
  for (const ModelFile::Bone &bone : file->bones)
    pose.push_back(bone.rest);
  bones.resize(file->bones.size());
  models.reserve(file->parts.size()); // cảnh giữ địa chỉ, không được dời chỗ
  for (const ModelFile::Part &part : file->parts)
    models.emplace_back(Vec3(), std::make_shared<Mesh>(part.mesh)).name = part.name;
  update(0);
}

void AnimatedModel::addTo(Scene &scene) {
  for (Model &model : models)
    scene.addModel(&model);
}

void AnimatedModel::removeFrom(Scene &scene) {
  for (Model &model : models)
    scene.removeModel(&model);
}

static int clipOrThrow(const ModelFile &file, const std::string &name) {
  const int clip = file.findClip(name);
  if (clip < 0)
    throw std::invalid_argument("Model has no animation named " + name);
  return clip;
}

void AnimatedModel::play(const std::string &name, float fadeSeconds, bool loop, float speed) {
  const int clip = clipOrThrow(*file, name);
  if (current.clip == clip && current.loop == loop) {
    current.speed = speed;
    return;
  }
  // pha từ đúng tư thế đang đứng, kể cả khi đang pha dở động tác khác, nên không bao giờ giật
  before = pose;
  fade = fadeSeconds > 0 ? 0.0f : 1.0f;
  fadeTime = fadeSeconds;
  current = {clip, 0, speed, loop};
}

void AnimatedModel::playOver(const std::string &name, const std::string &fromBone, float speed) {
  const int root = file->findBone(fromBone);
  if (root < 0)
    throw std::invalid_argument("Model has no bone named " + fromBone);
  over = {clipOrThrow(*file, name), 0, speed, false};
  overBones.assign(file->bones.size(), false);
  for (size_t i = root; i < file->bones.size(); i++) {
    const int parent = file->bones[i].parent;
    overBones[i] = static_cast<int>(i) == root || (parent >= 0 && overBones[parent]);
  }
}

bool AnimatedModel::isFinished() const {
  return current.clip >= 0 && !current.loop && current.time >= file->clips[current.clip].length;
}

void AnimatedModel::showPart(const std::string &name, bool shown) {
  for (size_t i = 0; i < models.size(); i++)
    if (file->parts[i].name == name)
      models[i].mesh = shown ? std::make_shared<Mesh>(file->parts[i].mesh) : nullptr;
}

void AnimatedModel::setMaterial(const std::shared_ptr<Material> &material) {
  for (Model &model : models)
    model.material = material;
}

Model &AnimatedModel::getPart(const std::string &name) {
  for (size_t i = 0; i < models.size(); i++)
    if (file->parts[i].name == name)
      return models[i];
  throw std::invalid_argument("Model has no part named " + name);
}

void AnimatedModel::setVisible(bool visible) {
  for (Model &model : models)
    model.visible = visible;
}

void AnimatedModel::advance(Playing &playing, float seconds) const {
  if (playing.clip < 0)
    return;
  const float length = file->clips[playing.clip].length;
  playing.time += seconds * playing.speed;
  if (playing.loop && length > 0)
    playing.time -= std::floor(playing.time / length) * length;
  else
    playing.time = std::clamp(playing.time, 0.0f, length);
}

// ghi tư thế của động tác tại thời điểm đang chạy vào out, xương nào không có thì giữ nguyên
void AnimatedModel::apply(const Playing &playing, std::vector<Pose> &out) const {
  if (playing.clip < 0)
    return;
  for (const ModelFile::Track &track : file->clips[playing.clip].tracks) {
    // mốc đầu tiên nằm sau thời điểm này
    const auto after = std::upper_bound(track.times.begin(), track.times.end(), playing.time);
    const size_t next = (std::min)(static_cast<size_t>(after - track.times.begin()),
                                   track.times.size() - 1);
    const size_t last = next > 0 && after != track.times.end() ? next - 1 : next;
    const float gap = track.times[next] - track.times[last];
    const float t = gap > 0 && !track.stepped
                        ? std::clamp((playing.time - track.times[last]) / gap, 0.0f, 1.0f) : 0.0f;
    const Quat &a = track.values[last], &b = track.values[next];
    Pose &bone = out[track.bone];
    if (track.kind == ModelFile::Track::Kind::TURN) {
      bone.turn = Quat::mix(a, b, t);
    } else {
      const Vec3 v = mixVec(Vec3(a.x, a.y, a.z), Vec3(b.x, b.y, b.z), t);
      (track.kind == ModelFile::Track::Kind::MOVE ? bone.move : bone.scale) = v;
    }
  }
}

void AnimatedModel::update(float seconds) {
  advance(current, seconds);
  for (size_t i = 0; i < pose.size(); i++)
    pose[i] = file->bones[i].rest;
  apply(current, pose);
  if (fade < 1 && before.size() == pose.size()) {
    fade = (std::min)(1.0f, fade + seconds / fadeTime);
    const float t = fade * fade * (3 - 2 * fade); // vào ra êm
    for (size_t i = 0; i < pose.size(); i++)
      pose[i] = mixPose(before[i], pose[i], t);
  }

  if (over.clip >= 0) {
    advance(over, seconds);
    const float left = file->clips[over.clip].length - over.time;
    // vào nhanh, gần hết thì nhả dần về động tác toàn thân
    const float wanted = std::clamp(left / (std::max)(0.01f, over.speed) / 0.18f, 0.0f, 1.0f);
    overWeight = (std::min)(wanted, overWeight + seconds / overFade);
    std::vector<Pose> top = pose;
    apply(over, top);
    for (size_t i = 0; i < pose.size(); i++)
      if (overBones[i])
        pose[i] = mixPose(pose[i], top[i], overWeight);
    if (left <= 0) {
      over.clip = -1;
      overWeight = 0;
    }
  }

  // cha đứng trước con nên một lượt là đủ
  for (size_t i = 0; i < pose.size(); i++) {
    const int parent = file->bones[i].parent;
    bones[i] = parent >= 0 ? bones[parent] * matrixOf(pose[i]) : matrixOf(pose[i]);
  }
  for (auto &[bone, anchor] : anchors)
    placeAnchor(bone, anchor);
  pullMeshes();
}

// Kéo từng đỉnh theo xương: ma trận của xương x ma trận đưa đỉnh về xương lúc dán, pha theo độ dính
void AnimatedModel::pullMeshes() {
  parallelFor(static_cast<int>(models.size()), [&](int first, int last) {
    std::vector<Mat4> joints;
    for (int n = first; n < last; n++) {
      Model &model = models[n];
      model.position = position;
      model.orientation = orientation;
      model.scale = Vec3(scale, scale, scale);
      if (!model.mesh)
        continue;
      const ModelFile::Part &part = file->parts[n];
      joints.clear();
      if (part.glue.empty())
        joints.push_back(bones[part.bone]);
      for (size_t k = 0; k < part.joints.size(); k++)
        joints.push_back(bones[part.joints[k]] * part.toJoint[k]);

      for (size_t i = 0; i < part.mesh.vertices.size(); i++) {
        float m[3][4] = {};
        if (part.glue.empty()) {
          for (int row = 0; row < 3; row++)
            for (int column = 0; column < 4; column++)
              m[row][column] = joints[0].m[row][column];
        } else {
          const ModelFile::Glue &glue = part.glue[i];
          for (int k = 0; k < 4; k++)
            if (glue.weights[k] > 0)
              for (int row = 0; row < 3; row++)
                for (int column = 0; column < 4; column++)
                  m[row][column] += joints[glue.joints[k]].m[row][column] * glue.weights[k];
        }
        const Vertex &from = part.mesh.vertices[i];
        Vertex &to = model.mesh->vertices[i];
        const Vec3 &p = from.positon, &d = from.normalize;
        to.positon = Vec3(m[0][0] * p.x + m[0][1] * p.y + m[0][2] * p.z + m[0][3],
                          m[1][0] * p.x + m[1][1] * p.y + m[1][2] * p.z + m[1][3],
                          m[2][0] * p.x + m[2][1] * p.y + m[2][2] * p.z + m[2][3]);
        to.normalize = Vec3(m[0][0] * d.x + m[0][1] * d.y + m[0][2] * d.z,
                            m[1][0] * d.x + m[1][1] * d.y + m[1][2] * d.z,
                            m[2][0] * d.x + m[2][1] * d.y + m[2][2] * d.z).normalize();
      }
    }
  });
}

void AnimatedModel::placeAnchor(int bone, Model &anchor) const {
  const Mat4 &m = bones[bone];
  const auto column = [&](int i) { return Vec3(m.m[0][i], m.m[1][i], m.m[2][i]); };
  const auto length = [](const Vec3 &v) { return std::sqrt(Vec3::multi(v, v)); };
  const Vec3 x = column(0), y = column(1), z = column(2);
  anchor.position = position + orientation.rotate(column(3) * scale);
  anchor.orientation =
      orientation * Quat::fromAxes(x.normalize(), y.normalize(), z.normalize());
  anchor.scale = Vec3(length(x), length(y), length(z)) * scale;
}

Model &AnimatedModel::getBone(const std::string &name) {
  const int bone = file->findBone(name);
  if (bone < 0)
    throw std::invalid_argument("Model has no bone named " + name);
  const auto [found, added] = anchors.try_emplace(bone);
  if (added)
    placeAnchor(bone, found->second);
  return found->second;
}

Vec3 AnimatedModel::getBonePosition(const std::string &name) const {
  const int bone = file->findBone(name);
  if (bone < 0)
    throw std::invalid_argument("Model has no bone named " + name);
  const Mat4 &m = bones[bone];
  return position + orientation.rotate(Vec3(m.m[0][3], m.m[1][3], m.m[2][3]) * scale);
}
