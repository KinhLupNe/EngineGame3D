#include "engine/anim/AnimatedModel.h"
#include "engine/platform/Assert.h"
#include "engine/platform/Parallel.h"
#include <algorithm>
#include <cstring>
#include <cmath>
#include <stdexcept>
#include <utility>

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
  rebuild();
  update(0);
}

void AnimatedModel::rebuild() {
  const auto indexOf = [](const std::vector<std::string> &names, const std::string &name) {
    const auto found = std::find(names.begin(), names.end(), name);
    return found == names.end() ? -1 : static_cast<int>(found - names.begin());
  };
  std::vector<std::string> newParts, newClips, newBones;
  for (const ModelFile::Part &part : file->parts)
    newParts.push_back(part.name);
  for (const ModelFile::Clip &clip : file->clips)
    newClips.push_back(clip.name);
  for (const ModelFile::Bone &bone : file->bones)
    newBones.push_back(bone.name);

  const auto takeLook = [&](Model &model, size_t part, int old) {
    if (old < 0 || static_cast<const Look &>(model) == fileLooks[old])
      static_cast<Look &>(model) = file->parts[part].look;
  };
  if (newParts == partNames) { // vẫn những mảnh cũ: thay lưới tại chỗ, game đang giữ tham chiếu vẫn đúng
    for (size_t i = 0; i < models.size(); i++) {
      takeLook(models[i], i, static_cast<int>(i));
      if (models[i].mesh)
        models[i].mesh = std::make_shared<Mesh>(file->parts[i].mesh);
    }
  } else {
    std::vector<Model> fresh;
    fresh.reserve(file->parts.size()); // cảnh giữ địa chỉ, không được dời chỗ
    for (const ModelFile::Part &part : file->parts) {
      Model &model = fresh.emplace_back(Vec3(), std::make_shared<Mesh>(part.mesh));
      model.name = part.name;
      model.takesDecals = false; // người đi ngang vũng nước thì chân không bị tô thành nước
      const int old = indexOf(partNames, part.name);
      if (old >= 0) {
        static_cast<Look &>(model) = static_cast<const Look &>(models[old]);
        model.material = models[old].material;
        model.visible = models[old].visible;
        model.takesDecals = models[old].takesDecals;
        if (!models[old].mesh)
          model.mesh = nullptr; // game đang giấu mảnh này
      }
      takeLook(model, fresh.size() - 1, old);
    }
    models = std::move(fresh);
    if (shownIn)
      for (Model &model : models)
        shownIn->addModel(&model);
  }

  fileLooks.clear();
  for (const ModelFile::Part &part : file->parts)
    fileLooks.push_back(part.look);

  // mốc do code đặt thì giữ lại, mốc trong file thì lấy bản mới
  std::vector<std::vector<ModelFile::Mark>> own(file->clips.size());
  for (size_t i = 0; i < ownMarks.size(); i++)
    if (const int now = indexOf(newClips, clipNames[i]); now >= 0)
      own[now] = std::move(ownMarks[i]);
  ownMarks = std::move(own);

  const auto findClip = [&](int &clip) { clip = clip < 0 ? -1 : indexOf(newClips, clipNames[clip]); };
  findClip(current.clip);
  findClip(over.clip);
  for (int &clip : mixClips)
    findClip(clip);
  if (std::find(mixClips.begin(), mixClips.end(), -1) != mixClips.end()) {
    mix.clear();
    mixClips.clear();
  }
  if (newBones != boneNames) {
    over.clip = -1;
    overBlend = 1;
    before.clear();
    std::map<int, Model> kept; // game giữ tham chiếu tới các Model này nên phải dời nguyên cả nút
    while (!anchors.empty()) {
      auto node = anchors.extract(anchors.begin());
      if (const int now = indexOf(newBones, boneNames[node.key()]); now >= 0) {
        node.key() = now;
        kept.insert(std::move(node));
      } else {
        lost.push_back(std::move(node)); // xương không còn, để đồ gắn vào đó đứng yên tại chỗ
      }
    }
    anchors = std::move(kept);
  }
  pose.clear();
  for (const ModelFile::Bone &bone : file->bones)
    pose.push_back(bone.rest);
  bones.assign(file->bones.size(), Mat4());
  partNames = std::move(newParts);
  clipNames = std::move(newClips);
  boneNames = std::move(newBones);
  version = file->version;
  pulled.clear();
}

void AnimatedModel::addTo(Scene &scene) {
  shownIn = &scene;
  for (Model &model : models)
    scene.addModel(&model);
}

void AnimatedModel::removeFrom(Scene &scene) {
  if (shownIn == &scene)
    shownIn = nullptr;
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
  current = {clip, speed < 0 ? file->clips[clip].length : 0, speed, loop};
  mix.clear();
  mixClips.clear();
}

void AnimatedModel::replay(const std::string &name, float fadeSeconds, float speed) {
  clipOrThrow(*file, name);
  current.clip = -1;
  play(name, fadeSeconds, false, speed);
}

void AnimatedModel::playMix(const std::vector<MixPoint> &points, float value, float fadeSeconds) {
  mixValue = value;
  if (mix == points)
    return;
  if (points.empty())
    throw std::invalid_argument("playMix needs at least one animation");
  std::vector<int> clips;
  for (size_t i = 0; i < points.size(); i++) {
    if (i > 0 && points[i].at <= points[i - 1].at)
      throw std::invalid_argument("playMix points must go up");
    clips.push_back(clipOrThrow(*file, points[i].clip));
  }
  before = pose;
  fade = fadeSeconds > 0 ? 0.0f : 1.0f;
  fadeTime = fadeSeconds;
  current.clip = -1;
  phase = 0;
  mix = points;
  mixClips = std::move(clips);
}

void AnimatedModel::showAt(const std::string &clip, float time) {
  play(clip, 0);
  current.time = std::clamp(time, 0.0f, file->clips[current.clip].length);
  fade = 1;
  update(0);
}

void AnimatedModel::addMark(const std::string &clip, float time, const std::string &name) {
  ownMarks[clipOrThrow(*file, clip)].push_back({time, name});
}

bool AnimatedModel::passedMark(const std::string &name) const {
  return std::find(passed.begin(), passed.end(), name) != passed.end();
}

void AnimatedModel::pass(int clip, float from, float to, bool wrapped, bool atEnd) {
  const auto between = [&](float time) {
    if (wrapped)
      return time >= from || time < to;
    if (from > to) // đang chạy ngược
      return time > to && time <= from;
    return time >= from && (time < to || (atEnd && from < to && time <= to));
  };
  for (const std::vector<ModelFile::Mark> *list : {&file->clips[clip].marks, &std::as_const(ownMarks)[clip]})
    for (const ModelFile::Mark &mark : *list)
      if (mark.time <= file->clips[clip].length && between(mark.time))
        passed.push_back(mark.name);
}

// đang nằm giữa hai động tác nào, và nghiêng về cái sau bao nhiêu
static std::pair<size_t, float> mixPlace(const std::vector<AnimatedModel::MixPoint> &mix, float value) {
  size_t i = 0;
  while (i + 2 < mix.size() && value > mix[i + 1].at)
    i++;
  if (mix.size() < 2)
    return {0, 0.0f};
  return {i, std::clamp((value - mix[i].at) / (mix[i + 1].at - mix[i].at), 0.0f, 1.0f)};
}

void AnimatedModel::advanceMix(float seconds) {
  const auto [first, t] = mixPlace(mix, mixValue);
  const size_t second = (std::min)(first + 1, mix.size() - 1);
  const float a = file->clips[mixClips[first]].length, b = file->clips[mixClips[second]].length;
  const float length = (std::max)(0.01f, a + (b - a) * t);
  const float rate = mix.back().at > 0 ? (std::max)(1.0f, mixValue / mix.back().at) : 1.0f;
  const float from = phase, raw = phase + seconds * rate / length;
  phase = raw - std::floor(raw);
  const int louder = mixClips[t < 0.5f ? first : second]; // chỉ nghe mốc của động tác đang rõ hơn
  if (seconds > 0)
    pass(louder, from * file->clips[louder].length, phase * file->clips[louder].length, raw >= 1, false);
}

void AnimatedModel::playOver(const std::string &name, const std::string &fromBone, float speed, bool loop) {
  const int root = file->findBone(fromBone);
  if (root < 0)
    throw std::invalid_argument("Model has no bone named " + fromBone);
  const int clip = clipOrThrow(*file, name);
  if (over.clip >= 0) {
    overBefore = pose;
    if (overBlend >= 1)
      overMoved.assign(file->bones.size(), false);
    for (size_t i = 0; i < overBones.size(); i++)
      overMoved[i] = overMoved[i] || overBones[i];
    overBlend = 0;
  }
  overLeaving = false;
  over = {clip, speed < 0 ? file->clips[clip].length : 0, speed, loop};
  overBones.assign(file->bones.size(), false);
  for (size_t i = root; i < file->bones.size(); i++) {
    const int parent = file->bones[i].parent;
    overBones[i] = static_cast<int>(i) == root || (parent >= 0 && overBones[parent]);
    if (overBlend < 1)
      overMoved[i] = overMoved[i] || overBones[i];
  }
}

void AnimatedModel::stopOver(float fadeSeconds) {
  overLeaving = over.clip >= 0;
  overFade = (std::max)(0.001f, fadeSeconds);
}

bool AnimatedModel::isFinished() const {
  return current.clip >= 0 && !current.loop &&
         (current.speed < 0 ? current.time <= 0 : current.time >= file->clips[current.clip].length);
}

void AnimatedModel::showPart(const std::string &name, bool shown) {
  for (size_t i = 0; i < models.size(); i++)
    if (file->parts[i].name == name)
      models[i].mesh = shown ? std::make_shared<Mesh>(file->parts[i].mesh) : nullptr;
  pulled.clear();
  pullMeshes(); // không thì mảnh vừa hiện nằm sai chỗ một khung hình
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

void AnimatedModel::advance(Playing &playing, float seconds) {
  if (playing.clip < 0)
    return;
  const float length = file->clips[playing.clip].length, from = playing.time;
  const float raw = from + seconds * playing.speed;
  const bool wrapped = playing.loop && length > 0 && (raw >= length || raw < 0);
  if (playing.loop && length > 0)
    playing.time = raw - std::floor(raw / length) * length;
  else
    playing.time = std::clamp(raw, 0.0f, length);
  if (seconds > 0)
    pass(playing.clip, from, playing.time, wrapped, !playing.loop && playing.time >= length);
}

// ghi tư thế của động tác tại thời điểm time vào out, xương nào không có thì giữ nguyên
void AnimatedModel::apply(int clip, float time, std::vector<Pose> &out) const {
  if (clip < 0)
    return;
  for (const ModelFile::Track &track : file->clips[clip].tracks) {
    // mốc đầu tiên nằm sau thời điểm này
    const auto after = std::upper_bound(track.times.begin(), track.times.end(), time);
    const size_t next = (std::min)(static_cast<size_t>(after - track.times.begin()),
                                   track.times.size() - 1);
    const size_t last = next > 0 && after != track.times.end() ? next - 1 : next;
    const float gap = track.times[next] - track.times[last];
    const float t = gap > 0 && !track.stepped
                        ? std::clamp((time - track.times[last]) / gap, 0.0f, 1.0f) : 0.0f;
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
  if (file->version != version)
    rebuild();
  passed.clear();
  for (size_t i = 0; i < pose.size(); i++)
    pose[i] = file->bones[i].rest;
  if (!mix.empty()) {
    advanceMix(seconds);
    const auto [first, t] = mixPlace(mix, mixValue);
    std::vector<Pose> second = pose;
    apply(mixClips[first], phase * file->clips[mixClips[first]].length, pose);
    if (t > 0) {
      const int clip = mixClips[first + 1];
      apply(clip, phase * file->clips[clip].length, second);
      for (size_t i = 0; i < pose.size(); i++)
        pose[i] = mixPose(pose[i], second[i], t);
    }
  } else {
    advance(current, seconds);
    apply(current.clip, current.time, pose);
  }
  if (fade < 1 && before.size() == pose.size()) {
    fade = (std::min)(1.0f, fade + seconds / fadeTime);
    const float t = fade * fade * (3 - 2 * fade); // vào ra êm
    for (size_t i = 0; i < pose.size(); i++)
      pose[i] = mixPose(before[i], pose[i], t);
  }

  if (over.clip >= 0) {
    advance(over, seconds);
    const float left = over.speed < 0 ? over.time : file->clips[over.clip].length - over.time;
    if (overLeaving) {
      overWeight -= seconds / overFade;
    } else {
      // vào nhanh, gần hết thì nhả dần về động tác toàn thân
      const float wanted = over.loop ? 1.0f : std::clamp(left / (std::max)(0.01f, std::abs(over.speed)) / 0.18f, 0.0f, 1.0f);
      overWeight = (std::min)(wanted, overWeight + seconds / 0.1f);
    }
    overWeight = (std::max)(0.0f, overWeight);
    std::vector<Pose> top = pose;
    apply(over.clip, over.time, top);
    for (size_t i = 0; i < pose.size(); i++)
      if (overBones[i])
        pose[i] = mixPose(pose[i], top[i], overWeight);
    if (overLeaving ? overWeight <= 0 : !over.loop && left <= 0) {
      over.clip = -1;
      overWeight = 0;
      overLeaving = false;
    }
  }
  if (overBlend < 1 && overBefore.size() == pose.size()) {
    overBlend = (std::min)(1.0f, overBlend + seconds / 0.1f);
    const float t = overBlend * overBlend * (3 - 2 * overBlend);
    for (size_t i = 0; i < pose.size(); i++)
      if (overMoved[i])
        pose[i] = mixPose(overBefore[i], pose[i], t);
  }

  ASSERT(pose.size() == bones.size() && pose.size() == file->bones.size(), "số xương không khớp với file mô hình");
  // cha đứng trước con nên một lượt là đủ
  for (size_t i = 0; i < pose.size(); i++) {
    const int parent = file->bones[i].parent;
    bones[i] = parent >= 0 ? bones[parent] * matrixOf(pose[i]) : matrixOf(pose[i]);
  }
  for (auto &[bone, anchor] : anchors)
    placeAnchor(bone, anchor);
  pullMeshes();
}

// Ma trận này có lật gương, hay kéo dài các trục không đều nhau không. Có thì pháp tuyến phải tính khác.
static bool isSkewed(const Mat4 &m) {
  const auto column = [&](int i) { return Vec3(m.m[0][i], m.m[1][i], m.m[2][i]); };
  const Vec3 x = column(0), y = column(1), z = column(2);
  const float a = Vec3::multi(x, x), b = Vec3::multi(y, y), c = Vec3::multi(z, z), most = (std::max)({a, b, c}) * 0.02f;
  return std::abs(a - b) > most || std::abs(b - c) > most || Vec3::multi(x * y, z) < 0;
}

// Kéo từng đỉnh theo xương: ma trận của xương x ma trận đưa đỉnh về xương lúc dán, pha theo độ dính
void AnimatedModel::pullMeshes() {
  const bool still = pulled.size() == bones.size() && std::memcmp(pulled.data(), bones.data(), bones.size() * sizeof(Mat4)) == 0;
  if (still) { // đồ vật đứng yên, hay động tác đã hết
    for (Model &model : models) {
      model.position = position;
      model.orientation = orientation;
      model.scale = Vec3(scale, scale, scale);
    }
    return;
  }
  pulled = bones;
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
      const bool skewed = std::any_of(joints.begin(), joints.end(), isSkewed);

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
        if (skewed) { // nhân chéo hai cột còn lại, như Model::getNormalMatrix
          const Vec3 x(m[0][0], m[1][0], m[2][0]), y(m[0][1], m[1][1], m[2][1]), z(m[0][2], m[1][2], m[2][2]);
          const Vec3 u = y * z, v = z * x, w = x * y;
          const float side = Vec3::multi(w, z) < 0 ? -1.0f : 1.0f; // lật gương
          to.normalize = ((u * d.x + v * d.y + w * d.z) * side).normalize();
          continue;
        }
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
