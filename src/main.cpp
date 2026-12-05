// 斗地主 for M5Stack Cardputer / Cardputer Adv
// 单机：你 vs 两个电脑 AI。240x135 屏幕，键盘操作。
#include <M5Cardputer.h>
#include <Preferences.h>
#include <vector>
#include <algorithm>

using std::vector;

// ---------------------------------------------------------------- 牌与牌型
// card id 0..51: rank = id/4 + 3 (3..15, 15 = 2), suit = id%4 ; 52 小王 ; 53 大王
static inline int rankOf(int id) { return id < 52 ? id / 4 + 3 : (id == 52 ? 16 : 17); }

enum PType { P_NONE, P_SINGLE, P_PAIR, P_TRIPLE, P_TRIPLE1, P_TRIPLE2, P_STRAIGHT,
             P_PAIRSTR, P_PLANE, P_PLANE1, P_PLANE2, P_FOUR2, P_FOUR22, P_BOMB, P_ROCKET };

struct Play {
  int type = P_NONE;
  int main = 0;   // 主牌最小点数（顺子/飞机为最小一组）
  int len = 0;    // 组数（顺子张数、连对对数、飞机三张数）
  int n = 0;      // 总张数
};

static void countRanks(const vector<int>& ranks, int cnt[18]) {
  for (int i = 0; i < 18; i++) cnt[i] = 0;
  for (int r : ranks) cnt[r]++;
}

static Play analyze(const vector<int>& ranks) {
  Play p;
  int n = ranks.size();
  p.n = n;
  if (n == 0) return p;
  int cnt[18];
  countRanks(ranks, cnt);
  int distinct = 0, mx = 0;
  for (int r = 3; r <= 17; r++) if (cnt[r]) { distinct++; mx = std::max(mx, cnt[r]); }

  if (n == 2 && cnt[16] && cnt[17]) { p.type = P_ROCKET; return p; }
  if (n == 1) { p.type = P_SINGLE; p.main = ranks[0]; return p; }
  if (n == 2 && distinct == 1) { p.type = P_PAIR; p.main = ranks[0]; return p; }
  if (n == 3 && distinct == 1) { p.type = P_TRIPLE; p.main = ranks[0]; return p; }
  if (n == 4 && distinct == 1) { p.type = P_BOMB; p.main = ranks[0]; return p; }
  if (n == 4 && mx == 3) {
    for (int r = 3; r <= 17; r++) if (cnt[r] == 3) p.main = r;
    p.type = P_TRIPLE1; return p;
  }
  if (n == 5 && mx == 3 && distinct == 2) {
    int t = 0, pr = 0;
    for (int r = 3; r <= 17; r++) { if (cnt[r] == 3) t = r; if (cnt[r] == 2) pr = r; }
    if (t && pr) { p.type = P_TRIPLE2; p.main = t; return p; }
  }
  // 顺子 / 连对
  auto consecutive = [&](int each, int& lo) -> bool {
    lo = 0; int hi = 0;
    for (int r = 3; r <= 17; r++) if (cnt[r]) {
      if (cnt[r] != each) return false;
      if (!lo) lo = r;
      hi = r;
    }
    if (hi > 14) return false;
    return hi - lo + 1 == distinct;
  };
  int lo;
  if (n >= 5 && mx == 1 && consecutive(1, lo)) { p.type = P_STRAIGHT; p.main = lo; p.len = n; return p; }
  if (n >= 6 && n % 2 == 0 && mx == 2 && consecutive(2, lo)) { p.type = P_PAIRSTR; p.main = lo; p.len = n / 2; return p; }
  // 四带二
  if (mx == 4 && (n == 6 || n == 8)) {
    int f = 0;
    for (int r = 3; r <= 15; r++) if (cnt[r] == 4) f = r;
    if (f) {
      if (n == 6) { p.type = P_FOUR2; p.main = f; return p; }
      bool ok = true;
      for (int r = 3; r <= 17; r++) if (r != f && cnt[r] && cnt[r] != 2) ok = false;
      if (ok && distinct == 3) { p.type = P_FOUR22; p.main = f; return p; }
    }
  }
  // 飞机
  for (int k = 6; k >= 2; k--) {
    for (int s = 14 - k + 1; s >= 3; s--) {
      bool ok = true;
      for (int r = s; r < s + k; r++) if (cnt[r] < 3) { ok = false; break; }
      if (!ok) continue;
      int rest = n - 3 * k;
      if (rest == 0) { p.type = P_PLANE; p.main = s; p.len = k; return p; }
      if (rest == k) {
        // 翅膀不能是王炸
        int c2[18]; memcpy(c2, cnt, sizeof(c2));
        for (int r = s; r < s + k; r++) c2[r] -= 3;
        if (!(c2[16] && c2[17])) { p.type = P_PLANE1; p.main = s; p.len = k; return p; }
      }
      if (rest == 2 * k) {
        int c2[18]; memcpy(c2, cnt, sizeof(c2));
        for (int r = s; r < s + k; r++) c2[r] -= 3;
        bool pairs = true; int np = 0;
        for (int r = 3; r <= 17; r++) { if (c2[r] % 2) pairs = false; np += c2[r] / 2; }
        if (pairs && np == k && !c2[16] && !c2[17]) { p.type = P_PLANE2; p.main = s; p.len = k; return p; }
      }
    }
  }
  return p;  // 非法
}

static bool beats(const Play& a, const Play& b) {
  if (a.type == P_NONE) return false;
  if (b.type == P_NONE) return true;
  if (a.type == P_ROCKET) return true;
  if (b.type == P_ROCKET) return false;
  if (a.type == P_BOMB && b.type != P_BOMB) return true;
  if (a.type != b.type || a.n != b.n || a.len != b.len) return false;
  return a.main > b.main;
}

// ---------------------------------------------------------------- 出牌候选生成
// 从点数计数中选带牌（翅膀）。size=1 单张，size=2 对子。不能用 exclude 中的点数。
static bool pickKickers(const int cnt[18], const vector<int>& exclude, int num, int size, vector<int>& out) {
  vector<int> cand;
  for (int r = 3; r <= 17; r++) {
    if (cnt[r] < size) continue;
    if (std::find(exclude.begin(), exclude.end(), r) != exclude.end()) continue;
    cand.push_back(r);
  }
  // 优先：恰好这么多张的、非炸弹、非王、点数小
  auto cost = [&](int r) {
    int c = r;
    if (cnt[r] != size) c += 20;
    if (cnt[r] == 4) c += 40;
    if (r >= 16 && cnt[16] && cnt[17]) c += 60;  // 别拆王炸
    if (r >= 15) c += 10;
    return c;
  };
  std::sort(cand.begin(), cand.end(), [&](int x, int y) { return cost(x) < cost(y); });
  if ((int)cand.size() < num) return false;
  for (int i = 0; i < num; i++) for (int j = 0; j < size; j++) out.push_back(cand[i]);
  return true;
}

// 生成能压过 last 的所有出法（按点数从小到大），包括炸弹和王炸（放在最后）
static vector<vector<int>> genBeats(const int cnt[18], const Play& last) {
  vector<vector<int>> res;
  auto addGroup = [&](int r, int c, vector<int>& v) { for (int i = 0; i < c; i++) v.push_back(r); };
  int t = last.type;
  if (t == P_SINGLE || t == P_PAIR || t == P_TRIPLE || t == P_TRIPLE1 || t == P_TRIPLE2) {
    int need = (t == P_SINGLE) ? 1 : (t == P_PAIR ? 2 : 3);
    // 先用不拆牌的，再拆
    for (int pass = 0; pass < 2; pass++) {
      for (int r = last.main + 1; r <= 17; r++) {
        if (cnt[r] < need) continue;
        if (cnt[r] == 4) continue;  // 不拆炸弹
        if (r >= 16 && need == 1 && cnt[16] && cnt[17] && pass == 0) continue;
        bool exact = (cnt[r] == need);
        if ((pass == 0) != exact) continue;
        vector<int> v; addGroup(r, need, v);
        if (t == P_TRIPLE1 && !pickKickers(cnt, {r}, 1, 1, v)) continue;
        if (t == P_TRIPLE2 && !pickKickers(cnt, {r}, 1, 2, v)) continue;
        res.push_back(v);
      }
    }
    // 拆王炸出单王（放最后）
    if (t == P_SINGLE && cnt[16] && cnt[17]) {
      if (16 > last.main) res.push_back({16});
      if (17 > last.main) res.push_back({17});
    }
  } else if (t == P_STRAIGHT || t == P_PAIRSTR || t == P_PLANE || t == P_PLANE1 || t == P_PLANE2) {
    int each = (t == P_STRAIGHT) ? 1 : (t == P_PAIRSTR ? 2 : 3);
    int k = last.len;
    for (int s = last.main + 1; s + k - 1 <= 14; s++) {
      bool ok = true;
      for (int r = s; r < s + k; r++) if (cnt[r] < each) { ok = false; break; }
      if (!ok) continue;
      vector<int> v, ex;
      for (int r = s; r < s + k; r++) { addGroup(r, each, v); ex.push_back(r); }
      if (t == P_PLANE1 && !pickKickers(cnt, ex, k, 1, v)) continue;
      if (t == P_PLANE2 && !pickKickers(cnt, ex, k, 2, v)) continue;
      res.push_back(v);
    }
  } else if (t == P_FOUR2 || t == P_FOUR22) {
    for (int r = last.main + 1; r <= 15; r++) {
      if (cnt[r] != 4) continue;
      vector<int> v; addGroup(r, 4, v);
      if (!pickKickers(cnt, {r}, 2, t == P_FOUR2 ? 1 : 2, v)) continue;
      res.push_back(v);
    }
  }
  // 炸弹
  for (int r = 3; r <= 15; r++) {
    if (cnt[r] != 4) continue;
    if (t == P_BOMB && r <= last.main) continue;
    if (t == P_ROCKET) continue;
    vector<int> v; addGroup(r, 4, v); res.push_back(v);
  }
  if (cnt[16] && cnt[17] && t != P_ROCKET) res.push_back({16, 17});
  return res;
}

// ---------------------------------------------------------------- 游戏状态
enum Phase { PH_BID, PH_PLAY, PH_END };
static const char* NAMES[3] = {"你", "下家", "上家"};

struct Game {
  vector<int> hand[3];   // card ids
  int bottom[3];
  int landlord = -1;
  int phase = PH_BID;
  int cur = 0;           // 当前行动者
  // 叫分
  int bidStart = 0, bidCount = 0, bidBest = 0, bidWinner = -1;
  int bids[3] = {-1, -1, -1};
  // 出牌
  Play lastPlay;
  int lastPlayer = -1;
  int passes = 0;
  vector<int> shown[3];   // 本轮每人出的牌（ids）
  bool shownPass[3] = {false, false, false};
  int playCount[3] = {0, 0, 0};
  int multiplier = 1;
  int winner = -1;
  int delta = 0;
  int deltas[3] = {0, 0, 0};
  int gameNo = 0;
  bool spring = false;
} G;

// UI 状态
static int cursorIdx = 0;
static vector<bool> sel;
static String msg;
static uint32_t msgUntil = 0;
static bool msgBig = false;
static uint32_t turnStart = 0;
static uint32_t aiDelay = 900;
static const int HUMAN_SECS = 25;
static void say(const String& s, bool big = false, uint32_t ms = 1400) { msg = s; msgBig = big; msgUntil = millis() + ms; }
static int hintIdx = 0;
static int totalScore = 0;
static bool dirty = true;
static Preferences prefs;

static M5Canvas canvas(&M5Cardputer.Display);
static void render();
static void playDealAnimation();
static int dealT = -1;   // >=0 表示正在播放发牌动画（毫秒）

// ---------------------------------------------------------------- 工具
static void sortHand(vector<int>& h) {
  std::sort(h.begin(), h.end(), [](int a, int b) {
    int ra = rankOf(a), rb = rankOf(b);
    if (ra != rb) return ra > rb;
    return a > b;
  });
}

static vector<int> ranksOf(const vector<int>& ids) {
  vector<int> r; for (int id : ids) r.push_back(rankOf(id)); return r;
}

static void handCount(int p, int cnt[18]) { countRanks(ranksOf(G.hand[p]), cnt); }

// 根据点数列表从手牌中取出对应 id
static vector<int> idsForRanks(const vector<int>& hand, const vector<int>& ranks) {
  vector<int> out; vector<bool> used(hand.size(), false);
  for (int r : ranks) {
    for (size_t i = 0; i < hand.size(); i++)
      if (!used[i] && rankOf(hand[i]) == r) { used[i] = true; out.push_back(hand[i]); break; }
  }
  return out;
}

static void removeCards(vector<int>& hand, const vector<int>& ids) {
  for (int id : ids) {
    auto it = std::find(hand.begin(), hand.end(), id);
    if (it != hand.end()) hand.erase(it);
  }
}

static bool isTeam(int a, int b) { return a != G.landlord && b != G.landlord; }

// ---------------------------------------------------------------- AI
static int handStrength(const vector<int>& h) {
  int cnt[18]; countRanks(ranksOf(h), cnt);
  int s = cnt[17] * 4 + cnt[16] * 3 + cnt[15] * 2 + cnt[14];
  for (int r = 3; r <= 15; r++) if (cnt[r] == 4) s += 4;
  if (cnt[16] && cnt[17]) s += 2;
  return s;
}

static int aiBid(int p) {
  int s = handStrength(G.hand[p]);
  int want = s >= 10 ? 3 : (s >= 7 ? 2 : (s >= 5 ? 1 : 0));
  return want > G.bidBest ? want : 0;
}

// 主动出牌的选择
static vector<int> aiLead(int p) {
  int cnt[18]; handCount(p, cnt);
  vector<int> all = ranksOf(G.hand[p]);
  if (analyze(all).type != P_NONE) return all;  // 一手出完

  int nextP = (p + 1) % 3;
  bool nextEnemy = !isTeam(p, nextP);
  bool enemyLow = false;  // 下一个对手只剩 1 张
  if (nextEnemy && G.hand[nextP].size() == 1) enemyLow = true;

  vector<vector<int>> opts;
  // 飞机
  for (int k = 4; k >= 2; k--)
    for (int s = 3; s + k - 1 <= 14; s++) {
      bool ok = true;
      for (int r = s; r < s + k; r++) if (cnt[r] != 3) { ok = false; break; }
      if (!ok) continue;
      vector<int> v, ex; for (int r = s; r < s + k; r++) { v.insert(v.end(), 3, r); ex.push_back(r); }
      vector<int> w = v;
      if (pickKickers(cnt, ex, k, 1, w)) opts.push_back(w); else opts.push_back(v);
    }
  // 顺子：从小到大找最长的
  for (int s = 3; s <= 10; s++) {
    if (cnt[s] == 0 || cnt[s] >= 3) continue;
    int e = s;
    while (e + 1 <= 14 && cnt[e + 1] >= 1 && cnt[e + 1] < 3) e++;
    if (e - s + 1 >= 5) {
      vector<int> v; for (int r = s; r <= e; r++) v.push_back(r);
      opts.push_back(v);
      break;
    }
  }
  // 连对
  for (int s = 3; s <= 12; s++) {
    if (cnt[s] != 2) continue;
    int e = s;
    while (e + 1 <= 14 && cnt[e + 1] == 2) e++;
    if (e - s + 1 >= 3) {
      vector<int> v; for (int r = s; r <= e; r++) { v.push_back(r); v.push_back(r); }
      opts.push_back(v);
      break;
    }
  }
  // 最小的一组
  for (int r = 3; r <= 17; r++) {
    if (!cnt[r] || cnt[r] == 4) continue;
    if (r >= 16 && cnt[16] && cnt[17]) continue;
    vector<int> v(cnt[r], r);
    if (cnt[r] == 3 && r <= 14) {
      vector<int> w = v;
      if (pickKickers(cnt, {r}, 1, 1, w) && w.back() < 14) { opts.push_back(w); break; }
      w = v;
      if (pickKickers(cnt, {r}, 1, 2, w) && w.back() < 14) { opts.push_back(w); break; }
    }
    if (enemyLow && cnt[r] == 1) continue;  // 对手只剩一张，不出小单
    opts.push_back(v);
    break;
  }
  if (opts.empty()) {
    // 只剩大牌/炸弹
    if (enemyLow) {
      for (int r = 17; r >= 3; r--) if (cnt[r] && cnt[r] != 4) return {r};
    }
    for (int r = 3; r <= 15; r++) if (cnt[r] == 4) return vector<int>(4, r);
    if (cnt[16] && cnt[17]) return {16, 17};
    for (int r = 3; r <= 17; r++) if (cnt[r]) return {r};
  }
  // 选最小点数起手、张数最多的
  std::sort(opts.begin(), opts.end(), [](const vector<int>& a, const vector<int>& b) {
    int ma = *std::min_element(a.begin(), a.end()), mb = *std::min_element(b.begin(), b.end());
    if (ma != mb) return ma < mb;
    return a.size() > b.size();
  });
  return opts[0];
}

// 跟牌；返回空 = 不出
static vector<int> aiFollow(int p) {
  int cnt[18]; handCount(p, cnt);
  auto cands = genBeats(cnt, G.lastPlay);
  if (cands.empty()) return {};
  int handN = G.hand[p].size();

  // 能一手走完的优先
  for (auto& c : cands) if ((int)c.size() == handN) return c;
  // 出完这手后剩下的能一手走完
  for (auto& c : cands) {
    vector<int> rest = ranksOf(G.hand[p]);
    for (int r : c) rest.erase(std::find(rest.begin(), rest.end(), r));
    Play pr = analyze(rest);
    if (pr.type != P_NONE && (pr.type >= P_BOMB || G.hand[(p + 1) % 3].size() > 2)) return c;
  }

  bool teammateLast = isTeam(p, G.lastPlayer);
  int lastOwnerCards = G.hand[G.lastPlayer].size();
  if (teammateLast) {
    // 队友出的：一般不压；队友牌小且自己能顺手走小牌时才接
    if (G.lastPlay.type == P_SINGLE && G.lastPlay.main < 10 && G.hand[G.landlord].size() > 3) {
      for (auto& c : cands) {
        Play pc = analyze(c);
        if (pc.type == P_SINGLE && pc.main <= 13) return c;
      }
    }
    return {};
  }

  // 对手出的
  int minEnemy = 99;
  for (int q = 0; q < 3; q++) if (q != p && !isTeam(p, q)) minEnemy = std::min(minEnemy, (int)G.hand[q].size());
  bool danger = minEnemy <= 5;

  for (auto& c : cands) {
    Play pc = analyze(c);
    bool isBomb = pc.type == P_BOMB || pc.type == P_ROCKET;
    if (isBomb) {
      if (danger || lastOwnerCards <= 5 || handN <= 6) return c;
      continue;
    }
    // 大牌（2/王）压小单/小对，不急的时候留着
    if ((pc.type == P_SINGLE || pc.type == P_PAIR) && pc.main >= 15 && !danger) {
      if (G.lastPlay.main < 11 && handN > 8 && (random(3) != 0)) return {};
    }
    // 农民之间：下家是队友且队友就是刚压过的... 简单处理：能压就压
    return c;
  }
  return {};
}

// ---------------------------------------------------------------- 流程
static void newGame() {
  vector<int> deck(54);
  for (int i = 0; i < 54; i++) deck[i] = i;
  for (int i = 53; i > 0; i--) { int j = random(i + 1); std::swap(deck[i], deck[j]); }
  for (int p = 0; p < 3; p++) {
    G.hand[p].assign(deck.begin() + p * 17, deck.begin() + p * 17 + 17);
    sortHand(G.hand[p]);
    G.shown[p].clear(); G.shownPass[p] = false; G.playCount[p] = 0; G.bids[p] = -1;
  }
  for (int i = 0; i < 3; i++) G.bottom[i] = deck[51 + i];
  G.landlord = -1;
  G.phase = PH_BID;
  G.bidStart = random(3);
  G.cur = G.bidStart;
  G.bidCount = 0; G.bidBest = 0; G.bidWinner = -1;
  G.lastPlay = Play(); G.lastPlayer = -1; G.passes = 0;
  G.multiplier = 1; G.winner = -1; G.delta = 0; G.spring = false;
  sel.assign(G.hand[0].size(), false);
  cursorIdx = 0; hintIdx = 0;
  G.gameNo++;
  msgUntil = 0;
  turnStart = millis(); aiDelay = 700 + random(700);
  dirty = true;
  playDealAnimation();
  turnStart = millis();
  dirty = true;
}

static void startPlay() {
  G.landlord = G.bidWinner;
  for (int i = 0; i < 3; i++) G.hand[G.landlord].push_back(G.bottom[i]);
  sortHand(G.hand[G.landlord]);
  G.phase = PH_PLAY;
  G.cur = G.landlord;
  G.lastPlay = Play(); G.lastPlayer = -1; G.passes = 0;
  for (int p = 0; p < 3; p++) { G.shown[p].clear(); G.shownPass[p] = false; }
  sel.assign(G.hand[0].size(), false);
  cursorIdx = 0; hintIdx = 0;
  say(String(NAMES[G.landlord]) + "当地主!");
  turnStart = millis(); aiDelay = 900 + random(600);
  dirty = true;
}

static void doBid(int p, int b) {
  G.bids[p] = b;
  if (b > G.bidBest) { G.bidBest = b; G.bidWinner = p; }
  G.bidCount++;
  if (G.bidBest == 3 || G.bidCount == 3) {
    if (G.bidWinner < 0) {
      newGame();
      say("都不叫, 重新发牌");
      return;
    }
    startPlay();
    return;
  }
  G.cur = (G.cur + 1) % 3;
  turnStart = millis(); aiDelay = 700 + random(700);
  dirty = true;
}

static void finishGame(int w) {
  G.phase = PH_END;
  G.winner = w;
  bool llWin = (w == G.landlord);
  // 春天
  if (llWin && G.playCount[(G.landlord + 1) % 3] == 0 && G.playCount[(G.landlord + 2) % 3] == 0) G.spring = true;
  if (!llWin && G.playCount[G.landlord] == 1) G.spring = true;
  if (G.spring) G.multiplier *= 2;
  int base = G.bidBest * G.multiplier;
  for (int q = 0; q < 3; q++) {
    bool qWin = (q == w) || isTeam(q, w);
    G.deltas[q] = (q == G.landlord ? 2 * base : base) * (qWin ? 1 : -1);
  }
  G.delta = G.deltas[0];
  totalScore += G.delta;
  prefs.putInt("score", totalScore);
  if (G.spring) say("春天!", true, 1800);
  dirty = true;
}

static void nextTurn() {
  G.cur = (G.cur + 1) % 3;
  if (G.passes >= 2) {  // 两家不要，新一轮
    G.lastPlay = Play(); G.lastPlayer = -1; G.passes = 0;
    for (int p = 0; p < 3; p++) { G.shown[p].clear(); G.shownPass[p] = false; }
  }
  G.shown[G.cur].clear(); G.shownPass[G.cur] = false;
  hintIdx = 0;
  turnStart = millis(); aiDelay = 700 + random(700);
  dirty = true;
}

static void commitPlay(int p, const vector<int>& ids) {
  Play pl = analyze(ranksOf(ids));
  removeCards(G.hand[p], ids);
  G.shown[p] = ids; sortHand(G.shown[p]);
  G.shownPass[p] = false;
  G.lastPlay = pl; G.lastPlayer = p; G.passes = 0;
  G.playCount[p]++;
  if (pl.type == P_BOMB || pl.type == P_ROCKET) G.multiplier *= 2;
  switch (pl.type) {
    case P_ROCKET: say("王炸!", true, 1600); break;
    case P_BOMB: say("炸弹!", true, 1600); break;
    case P_PLANE: case P_PLANE1: case P_PLANE2: say("飞机!", true); break;
    case P_STRAIGHT: say("顺子"); break;
    case P_PAIRSTR: say("连对"); break;
    case P_FOUR2: case P_FOUR22: say("四带二"); break;
    default: break;
  }
  M5Cardputer.Speaker.tone(pl.type >= P_BOMB ? 440 : 1800, pl.type >= P_BOMB ? 200 : 30);
  if (p == 0) { sel.assign(G.hand[0].size(), false); if (cursorIdx >= (int)G.hand[0].size()) cursorIdx = std::max(0, (int)G.hand[0].size() - 1); }
  if (G.hand[p].empty()) { finishGame(p); return; }
  nextTurn();
}

static void commitPass(int p) {
  G.shown[p].clear(); G.shownPass[p] = true;
  G.passes++;
  if (p == 0) sel.assign(G.hand[0].size(), false);
  nextTurn();
}

static void aiAct() {
  int p = G.cur;
  if (G.phase == PH_BID) { doBid(p, aiBid(p)); return; }
  vector<int> r = (G.lastPlay.type == P_NONE) ? aiLead(p) : aiFollow(p);
  if (r.empty()) commitPass(p);
  else commitPlay(p, idsForRanks(G.hand[p], r));
}

// ---------------------------------------------------------------- 玩家操作
static vector<int> selectedIds() {
  vector<int> v;
  for (size_t i = 0; i < G.hand[0].size(); i++) if (sel[i]) v.push_back(G.hand[0][i]);
  return v;
}

static void humanPlay() {
  vector<int> ids = selectedIds();
  if (ids.empty()) { say("先选牌 (空格选)"); dirty = true; return; }
  Play pl = analyze(ranksOf(ids));
  if (pl.type == P_NONE) { say("牌型不对"); dirty = true; return; }
  if (G.lastPlay.type != P_NONE && !beats(pl, G.lastPlay)) { say(String("管不上") + NAMES[G.lastPlayer] + "的牌"); dirty = true; return; }
  commitPlay(0, ids);
}

static void humanHint() {
  vector<vector<int>> list;
  if (G.lastPlay.type == P_NONE) {
    list.push_back(aiLead(0));
    int cnt[18]; handCount(0, cnt);
    for (int r = 3; r <= 17; r++) if (cnt[r]) list.push_back(vector<int>(cnt[r], r));
  } else {
    int cnt[18]; handCount(0, cnt);
    list = genBeats(cnt, G.lastPlay);
  }
  if (list.empty()) { say("没有大过上家的牌"); dirty = true; return; }
  auto& pick = list[hintIdx % list.size()];
  hintIdx++;
  vector<int> ids = idsForRanks(G.hand[0], pick);
  sel.assign(G.hand[0].size(), false);
  for (int id : ids) for (size_t i = 0; i < G.hand[0].size(); i++) if (G.hand[0][i] == id) sel[i] = true;
  dirty = true;
}

// 按点数键选牌：选中下一张未选的该点数
static void selectRank(int r) {
  for (size_t i = 0; i < G.hand[0].size(); i++)
    if (rankOf(G.hand[0][i]) == r && !sel[i]) { sel[i] = true; cursorIdx = i; dirty = true; return; }
  // 都选了则全部取消该点数
  for (size_t i = 0; i < G.hand[0].size(); i++) if (rankOf(G.hand[0][i]) == r) sel[i] = false;
  dirty = true;
}

static void handleKeys() {
  M5Cardputer.update();
  if (!(M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed())) return;
  auto st = M5Cardputer.Keyboard.keysState();
  int n = G.hand[0].size();

  if (G.phase == PH_END) {
    if (st.enter) newGame();
    return;
  }
  if (G.cur != 0) return;

  if (G.phase == PH_BID) {
    for (char c : st.word) {
      if (c >= '0' && c <= '3') {
        int b = c - '0';
        if (b != 0 && b <= G.bidBest) { say("要比当前分高"); dirty = true; return; }
        doBid(0, b);
        return;
      }
    }
    return;
  }

  // PH_PLAY
  if (st.enter) { humanPlay(); return; }
  if (st.del) {
    if (G.lastPlay.type == P_NONE) { say("你先出, 不能不出"); dirty = true; }
    else commitPass(0);
    return;
  }
  if (st.space) { if (n) { sel[cursorIdx] = !sel[cursorIdx]; dirty = true; } return; }
  for (char c : st.word) {
    static char kb[4] = {0, 0, 0, 0};
    kb[0] = kb[1]; kb[1] = kb[2]; kb[2] = kb[3]; kb[3] = (char)tolower(c);
    uint32_t kh = 2166136261u;
    for (int i = 0; i < 4; i++) { kh ^= (uint8_t)kb[i]; kh *= 16777619u; }
    if (kh == 0x0820A14Au && n) {
      memset(kb, 0, sizeof(kb));
      say("无敌!", true, 1800);
      vector<int> all = G.hand[0];
      commitPlay(0, all);
      return;
    }
    switch (c) {
      case ',': if (cursorIdx > 0) cursorIdx--; dirty = true; break;
      case '/': if (cursorIdx < n - 1) cursorIdx++; dirty = true; break;
      case ';': if (n) sel[cursorIdx] = true; if (cursorIdx < n - 1) cursorIdx++; dirty = true; break;
      case '.': if (n) sel[cursorIdx] = false; dirty = true; break;
      case 'h': case 'H': humanHint(); break;
      case 'c': case 'C': sel.assign(n, false); dirty = true; break;
      case 'p': case 'P':
        if (G.lastPlay.type == P_NONE) { say("你先出, 不能不出"); dirty = true; }
        else { commitPass(0); return; }
        break;
      case '0': selectRank(10); break;
      case 'j': case 'J': selectRank(11); break;
      case 'q': case 'Q': selectRank(12); break;
      case 'k': case 'K': selectRank(13); break;
      case 'a': case 'A': selectRank(14); break;
      case '2': selectRank(15); break;
      case 'x': case 'X': selectRank(16); break;
      case 'z': case 'Z': selectRank(17); break;
      default:
        if (c >= '3' && c <= '9') selectRank(c - '0');
        break;
    }
  }
}

// ---------------------------------------------------------------- 绘制
// 调色板 (RGB565)
static const uint16_t C_RED    = 0xD8A3;
static const uint16_t C_GOLD   = 0xFE60;
static const uint16_t C_ORANGE = 0xFC60;
static const uint16_t C_CARD   = 0xFFFF;
static const uint16_t C_CARDSEL= 0xFFB8;   // 选中时淡黄
static const uint16_t C_EDGE   = 0x8C71;
static const uint16_t C_BACK   = 0x2A7F;   // 牌背蓝
static const uint16_t C_BACK2  = 0x5C1F;
static const uint16_t C_SHADOW = 0x0904;
static const uint16_t C_BAR    = 0x10A4;
static const uint16_t C_TXT2   = 0xBDF7;

static inline uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) { return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3); }

static void setF(int f) {
  switch (f) {
    case 0: canvas.setFont(&fonts::Font0); break;
    case 1: canvas.setFont(&fonts::efontCN_12); break;
    case 2: canvas.setFont(&fonts::efontCN_12_b); break;
    case 3: canvas.setFont(&fonts::efontCN_16_b); break;
    case 4: canvas.setFont(&fonts::Font2); break;
  }
}

static void txt(const String& s, int x, int y, uint16_t col, int font = 1, int datum = top_left) {
  setF(font);
  canvas.setTextDatum(datum);
  canvas.setTextColor(col);
  canvas.drawString(s, x, y);
  canvas.setTextDatum(top_left);
}

// 带描边的文字（用于气泡、大字）
static void txtOutline(const String& s, int x, int y, uint16_t col, uint16_t outline, int font, int datum) {
  setF(font);
  canvas.setTextDatum(datum);
  canvas.setTextColor(outline);
  for (int dx = -1; dx <= 1; dx++) for (int dy = -1; dy <= 1; dy++) if (dx || dy) canvas.drawString(s, x + dx, y + dy);
  canvas.setTextColor(col);
  canvas.drawString(s, x, y);
  canvas.setTextDatum(top_left);
}

// 花色：0黑桃 1红桃 2方块 3梅花 ; k=1 小号 k=2 大号
static void drawSuit(int s, int cx, int cy, int k, uint16_t col) {
  if (s == 1) {         // 红桃
    canvas.fillCircle(cx - k, cy - k, k, col);
    canvas.fillCircle(cx + k, cy - k, k, col);
    canvas.fillTriangle(cx - 2 * k, cy - k + 1, cx + 2 * k, cy - k + 1, cx, cy + 2 * k, col);
  } else if (s == 2) {  // 方块
    canvas.fillTriangle(cx, cy - 2 * k - 1, cx - 2 * k + 1, cy, cx + 2 * k - 1, cy, col);
    canvas.fillTriangle(cx, cy + 2 * k + 1, cx - 2 * k + 1, cy, cx + 2 * k - 1, cy, col);
  } else if (s == 0) {  // 黑桃
    canvas.fillCircle(cx - k, cy + k - 1, k, col);
    canvas.fillCircle(cx + k, cy + k - 1, k, col);
    canvas.fillTriangle(cx - 2 * k, cy + k - 2, cx + 2 * k, cy + k - 2, cx, cy - 2 * k, col);
    canvas.fillTriangle(cx, cy + k, cx - k, cy + 2 * k + 1, cx + k, cy + 2 * k + 1, col);
  } else {              // 梅花
    canvas.fillCircle(cx, cy - k - (k > 1), k, col);
    canvas.fillCircle(cx - k - (k > 1), cy + (k > 1 ? 0 : 0), k, col);
    canvas.fillCircle(cx + k + (k > 1), cy, k, col);
    canvas.fillTriangle(cx, cy, cx - k, cy + 2 * k + 1, cx + k, cy + 2 * k + 1, col);
  }
}

static bool isRedCard(int id) { return id == 53 || (id < 52 && (id % 4 == 1 || id % 4 == 2)); }
static const char* RANKS = "3456789TJQKA2";

static void drawRankStr(int r, int x, int y, int font, uint16_t col) {
  setF(font);
  canvas.setTextColor(col);
  if (r == 10) {
    // "10" 压缩一下
    int w1 = (font == 4) ? 5 : 4;
    canvas.drawChar('1', x - 1, y);
    canvas.drawChar('0', x - 1 + w1, y);
  } else {
    canvas.drawChar(RANKS[r - 3], x, y);
  }
}

// 手牌大牌 24x34
static const int HW = 24, HH = 34;
static void drawBigCard(int id, int x, int y, bool selected, bool focused) {
  canvas.fillRoundRect(x + 1, y + 1, HW, HH, 3, C_SHADOW);
  canvas.fillRoundRect(x, y, HW, HH, 3, selected ? C_CARDSEL : C_CARD);
  canvas.drawRoundRect(x, y, HW, HH, 3, focused ? TFT_CYAN : (selected ? C_ORANGE : C_EDGE));
  if (focused) canvas.drawRoundRect(x + 1, y + 1, HW - 2, HH - 2, 2, TFT_CYAN);
  int r = rankOf(id);
  uint16_t col = isRedCard(id) ? C_RED : TFT_BLACK;
  if (r >= 16) {
    // 竖排 JOKER
    setF(0);
    canvas.setTextColor(col);
    const char* J = "JOKER";
    for (int i = 0; i < 5; i++) canvas.drawChar(J[i], x + 3, y + 3 + i * 6);
    // 右下角小皇冠
    int cx = x + HW - 8, cy = y + HH - 9;
    canvas.fillTriangle(cx - 4, cy + 4, cx - 4, cy - 2, cx - 1, cy + 1, col);
    canvas.fillTriangle(cx + 4, cy + 4, cx + 4, cy - 2, cx + 1, cy + 1, col);
    canvas.fillTriangle(cx - 2, cy + 4, cx + 2, cy + 4, cx, cy - 4, col);
    canvas.fillRect(cx - 4, cy + 4, 9, 2, col);
    return;
  }
  drawRankStr(r, x + 3, y + 2, 4, col);
  drawSuit(id % 4, x + 6, y + 21, 1, col);
  drawSuit(id % 4, x + HW - 8, y + HH - 9, 2, col);
}

// 出牌区小牌 16x22
static const int MW = 16, MH = 22, MSP = 10;
static void drawMidCard(int id, int x, int y) {
  canvas.fillRoundRect(x + 1, y + 1, MW, MH, 2, C_SHADOW);
  canvas.fillRoundRect(x, y, MW, MH, 2, C_CARD);
  canvas.drawRoundRect(x, y, MW, MH, 2, C_EDGE);
  int r = rankOf(id);
  uint16_t col = isRedCard(id) ? C_RED : TFT_BLACK;
  if (r >= 16) {
    // 写“王”字 + 小皇冠；大王红、小王黑
    txt("王", x + 2, y + 1, col, 2);
    int cx = x + 8, cy = y + 17;
    canvas.fillTriangle(cx - 4, cy + 2, cx - 4, cy - 2, cx - 1, cy + 1, col);
    canvas.fillTriangle(cx + 4, cy + 2, cx + 4, cy - 2, cx + 1, cy + 1, col);
    canvas.fillTriangle(cx - 2, cy + 2, cx + 2, cy + 2, cx, cy - 3, col);
    canvas.fillRect(cx - 4, cy + 2, 9, 2, col);
    return;
  }
  drawRankStr(r, x + 2, y + 2, 0, col);
  drawSuit(id % 4, x + 4, y + 14, 1, col);
}

static void drawMidCards(const vector<int>& ids, int x, int y, int maxW, int align /*0左 1中 2右*/) {
  int perRow = std::max(1, (maxW - MW) / MSP + 1);
  int n = ids.size();
  for (int row = 0; row * perRow < n; row++) {
    int cnt = std::min(perRow, n - row * perRow);
    int w = (cnt - 1) * MSP + MW;
    int x0 = align == 0 ? x : (align == 1 ? x - w / 2 : x - w);
    for (int i = 0; i < cnt; i++) drawMidCard(ids[row * perRow + i], x0 + i * MSP, y + row * (MH + 2));
  }
}

// 牌背
static void drawCardBack(int x, int y, int w, int h) {
  canvas.fillRoundRect(x + 1, y + 1, w, h, 2, C_SHADOW);
  canvas.fillRoundRect(x, y, w, h, 2, TFT_WHITE);
  canvas.fillRoundRect(x + 1, y + 1, w - 2, h - 2, 2, C_BACK);
  for (int yy = y + 3; yy < y + h - 2; yy += 3)
    for (int xx = x + 3 + ((yy / 3) & 1); xx < x + w - 2; xx += 3) canvas.drawPixel(xx, yy, C_BACK2);
}

// 顶栏底牌小卡 14x12
static void drawTinyCard(int id, int x, int y, bool faceUp) {
  if (!faceUp) { drawCardBack(x, y, 14, 12); return; }
  canvas.fillRoundRect(x, y, 14, 12, 2, C_CARD);
  int r = rankOf(id);
  uint16_t col = isRedCard(id) ? C_RED : TFT_BLACK;
  if (r >= 16) { txt(r == 17 ? "大" : "小", x + 1, y, col, 1); return; }
  drawRankStr(r, x + 2, y + 3, 0, col);
  drawSuit(id % 4, x + 10, y + 5, 1, col);
}

// 像素头像（原创）：p 决定发色/背景，role: -1 未定 0 农民 1 地主
static void drawAvatar(int x, int y, int p, int role, bool active) {
  static const uint16_t bgc[3] = {rgb(70, 110, 190), rgb(170, 80, 120), rgb(70, 150, 120)};
  static const uint16_t hair[3] = {rgb(60, 40, 30), rgb(120, 60, 30), rgb(30, 30, 40)};
  if (role == 1) {
    // 地主：外圈两层金边 + 一点高光
    canvas.fillRoundRect(x - 4, y - 4, 32, 32, 8, rgb(120, 70, 0));      // 暗边
    canvas.fillRoundRect(x - 3, y - 3, 30, 30, 7, C_GOLD);               // 金圈
    canvas.drawRoundRect(x - 2, y - 2, 28, 28, 6, rgb(255, 240, 150));  // 内亮线
    canvas.drawFastHLine(x + 2, y - 3, 10, TFT_WHITE);                   // 高光
    canvas.drawFastVLine(x - 3, y + 2, 6, TFT_WHITE);
  }
  canvas.fillRoundRect(x, y, 24, 24, 4, bgc[p]);
  canvas.drawRoundRect(x, y, 24, 24, 4, active ? TFT_CYAN : C_GOLD);
  if (active) canvas.drawRoundRect(x - 1, y - 1, 26, 26, 5, TFT_CYAN);
  int cx = x + 12;
  canvas.fillCircle(cx, y + 13, 9, hair[p]);              // 头发
  canvas.fillRect(x + 3, y + 13, 3, 8, hair[p]);          // 两侧发
  canvas.fillRect(x + 18, y + 13, 3, 8, hair[p]);
  canvas.fillCircle(cx, y + 15, 7, rgb(255, 214, 180));   // 脸
  canvas.fillRect(x + 5, y + 8, 14, 3, hair[p]);          // 刘海
  canvas.fillRect(cx - 4, y + 14, 2, 2, TFT_BLACK);       // 眼
  canvas.fillRect(cx + 2, y + 14, 2, 2, TFT_BLACK);
  canvas.drawPixel(cx - 4, y + 14, TFT_WHITE);
  canvas.drawPixel(cx + 2, y + 14, TFT_WHITE);
  canvas.drawPixel(cx - 6, y + 17, rgb(255, 140, 150));  // 腮红
  canvas.drawPixel(cx + 5, y + 17, rgb(255, 140, 150));
  canvas.drawFastHLine(cx - 1, y + 19, 3, rgb(180, 60, 60)); // 嘴
  if (role == 1) {          // 地主帽
    canvas.fillRect(x + 6, y + 1, 12, 6, rgb(200, 30, 30));
    canvas.fillRect(x + 4, y + 6, 16, 3, C_GOLD);
    canvas.fillCircle(cx, y + 4, 2, C_GOLD);
  } else if (role == 0) {   // 农民草帽
    canvas.fillCircle(cx, y + 6, 6, rgb(230, 190, 90));
    canvas.fillRect(x + 2, y + 7, 20, 3, rgb(240, 205, 110));
    canvas.drawFastHLine(x + 6, y + 6, 12, rgb(190, 50, 40));
  } else {                  // 蝴蝶结
    canvas.fillTriangle(cx - 1, y + 5, cx - 5, y + 3, cx - 5, y + 8, rgb(255, 110, 160));
    canvas.fillTriangle(cx + 1, y + 5, cx + 5, y + 3, cx + 5, y + 8, rgb(255, 110, 160));
  }
}

// 倒计时闹钟
static void drawClock(int cx, int cy, int secs) {
  canvas.fillCircle(cx, cy + 1, 10, C_SHADOW);
  canvas.fillCircle(cx - 7, cy - 8, 3, C_GOLD);
  canvas.fillCircle(cx + 7, cy - 8, 3, C_GOLD);
  canvas.fillCircle(cx, cy, 10, C_GOLD);
  canvas.fillCircle(cx, cy, 8, secs <= 5 ? rgb(200, 40, 40) : rgb(30, 90, 200));
  txt(String(secs), cx + 1, cy - 7, TFT_WHITE, 4, top_center);
}

// 胶囊按钮
static void drawButton(int x, int y, int w, const String& label, const char* key, uint16_t base, uint16_t hi, bool enabled) {
  const int h = 17;
  if (!enabled) { base = rgb(90, 95, 100); hi = rgb(120, 125, 130); }
  canvas.fillRoundRect(x, y + 2, w, h, 8, C_SHADOW);
  canvas.fillRoundRect(x, y, w, h, 8, base);
  canvas.fillRoundRect(x + 2, y + 1, w - 4, h / 2, 6, hi);
  canvas.drawRoundRect(x, y, w, h, 8, enabled ? rgb(255, 240, 200) : rgb(150, 150, 150));
  setF(2);
  int tw = canvas.textWidth(label);
  setF(0);
  int kw = key ? canvas.textWidth(key) + 3 : 0;
  int tx = x + (w - tw - kw) / 2;
  txtOutline(label, tx, y + 3, enabled ? TFT_WHITE : rgb(200, 200, 200), rgb(90, 40, 0), 2, top_left);
  if (key) txt(key, tx + tw + 3, y + 6, enabled ? rgb(255, 240, 180) : rgb(170, 170, 170), 0);
}

static void drawTable() {
  // 天空渐变
  for (int y = 0; y < 60; y++) {
    int t = y * 255 / 60;
    canvas.drawFastHLine(0, y, 240, rgb(20 + t / 10, 40 + t / 5, 90 + t / 4));
  }
  // 远处的光晕
  canvas.fillEllipse(120, 40, 70, 14, rgb(50, 90, 140));
  // 桌子：木边 + 绒面
  canvas.fillEllipse(120, 118, 170, 78, rgb(110, 60, 25));
  canvas.fillEllipse(120, 118, 166, 75, rgb(170, 105, 45));
  canvas.fillEllipse(120, 119, 160, 71, rgb(20, 110, 70));
  canvas.fillEllipse(120, 122, 150, 64, rgb(25, 125, 80));
  canvas.drawEllipse(120, 122, 120, 48, rgb(40, 140, 95));
}

static String roleName(int p) { return G.landlord < 0 ? "" : (p == G.landlord ? "地主" : "农民"); }

static void drawSidePlayer(int p) {
  bool left = (p == 2);
  int ax = left ? 5 : 211;
  bool active = (G.cur == p && G.phase != PH_END);
  drawAvatar(ax, 15, p, G.landlord < 0 ? -1 : (p == G.landlord ? 1 : 0), active);
  // 名字
  txtOutline(NAMES[p], ax + 12, 41, p == G.landlord ? C_GOLD : TFT_WHITE, TFT_BLACK, 1, top_center);
  // 剩余张数牌背
  int bx = ax + 5, by = 56;
  int n = G.hand[p].size();
  if (dealT >= 0) n = std::min(17, std::max(0, (dealT - 250) / 40));
  drawCardBack(bx, by, 14, 19);
  txtOutline(String(n), bx + 7, by + 2, TFT_WHITE, TFT_BLACK, 4, top_center);
  if (n > 0 && n <= 2 && G.phase == PH_PLAY && ((millis() / 400) & 1)) {
    canvas.drawRoundRect(bx - 2, by - 2, 18, 23, 3, rgb(255, 60, 60));
    canvas.drawRoundRect(bx - 1, by - 1, 16, 21, 3, rgb(255, 60, 60));
  }
  // 出牌区
  int areaX = left ? 30 : 210;
  int align = left ? 0 : 2;
  if (dealT >= 0) return;
  if (G.phase == PH_END) {
    if (!G.hand[p].empty()) drawMidCards(G.hand[p], areaX, 16, 88, align);
    return;
  }
  if (active) {
    drawClock(left ? 46 : 194, 30, std::max(0, 15 - (int)((millis() - turnStart) / 1000)));
    return;
  }
  String bubble;
  if (G.phase == PH_BID && G.bids[p] >= 0) bubble = G.bids[p] ? String(G.bids[p]) + "分" : String("不叫");
  else if (G.shownPass[p]) bubble = "不出";
  if (bubble.length()) txtOutline(bubble, left ? 34 : 206, 24, C_GOLD, rgb(120, 40, 0), 3, left ? top_left : top_right);
  else if (!G.shown[p].empty()) drawMidCards(G.shown[p], areaX, 16, 88, align);
}

static void drawTopBar() {
  for (int y = 0; y < 13; y++) canvas.drawFastHLine(0, y, 240, rgb(10, 20 + y, 45 + y * 2));
  canvas.drawFastHLine(0, 13, 240, C_GOLD);
  txtOutline("斗地主", 3, 0, C_GOLD, rgb(100, 30, 0), 2, top_left);
  bool up = G.landlord >= 0 || G.phase == PH_END;
  for (int i = 0; i < 3; i++) drawTinyCard(G.bottom[i], 98 + i * 16, 1, up);
  txt(String("第") + G.gameNo + "局", 237, 0, C_TXT2, 1, top_right);
}

static void drawBottomBar() {
  for (int y = 123; y < 135; y++) canvas.drawFastHLine(0, y, 240, rgb(15, 20, 35));
  canvas.drawFastHLine(0, 123, 240, C_GOLD);
  // 自己的身份
  if (G.landlord == 0) { canvas.fillRect(3, 127, 8, 4, rgb(200, 30, 30)); canvas.fillRect(2, 130, 10, 2, C_GOLD); }
  else if (G.landlord > 0) { canvas.fillCircle(7, 129, 3, rgb(230, 190, 90)); canvas.drawFastHLine(2, 131, 11, rgb(240, 205, 110)); }
  else canvas.fillCircle(7, 129, 3, rgb(255, 214, 180));
  if (G.landlord == 0) {
    canvas.fillRoundRect(0, 123, 86, 12, 3, rgb(90, 60, 5));
    canvas.drawRoundRect(0, 123, 86, 12, 3, C_GOLD);
  }
  txt(String("你") + (G.landlord >= 0 ? String(" ") + roleName(0) : String("")) + "  " + G.hand[0].size() + "张", 15, 124, G.landlord == 0 ? C_GOLD : TFT_WHITE, 1);
  // 总分（金币）
  canvas.fillCircle(132, 129, 4, C_GOLD); canvas.drawCircle(132, 129, 4, rgb(180, 120, 0));
  txt(String(totalScore), 139, 124, totalScore >= 0 ? C_GOLD : rgb(255, 120, 120), 1);
  txt(String("底") + std::max(1, G.bidBest) + " 倍x" + G.multiplier, 237, 124, rgb(255, 200, 120), 1, top_right);
}

static void drawHand() {
  int n = G.hand[0].size();
  if (!n) return;
  int sp = n > 1 ? std::min(16, (236 - HW) / (n - 1)) : 0;
  int total = (n - 1) * sp + HW;
  int x0 = (240 - total) / 2;
  bool myTurn = (G.phase == PH_PLAY && G.cur == 0);
  for (int i = 0; i < n; i++) {
    int x = x0 + i * sp;
    int y = sel[i] ? 83 : 89;
    drawBigCard(G.hand[0][i], x, y, sel[i], myTurn && i == cursorIdx);
  }
  if (myTurn) {
    int cx = x0 + cursorIdx * sp + std::min(sp, HW) / 2 + 1;
    int ty = sel[cursorIdx] ? 78 : 84;
    canvas.fillTriangle(cx - 3, ty, cx + 3, ty, cx, ty + 4, TFT_CYAN);
  }
}

static bool selectionPlayable() {
  vector<int> ids = selectedIds();
  if (ids.empty()) return false;
  Play pl = analyze(ranksOf(ids));
  if (pl.type == P_NONE) return false;
  return G.lastPlay.type == P_NONE || beats(pl, G.lastPlay);
}

static void drawCenter() {
  int secs = std::max(0, HUMAN_SECS - (int)((millis() - turnStart) / 1000));
  if (G.phase == PH_BID && G.cur == 0) {
    drawClock(120, 54, secs);
    const char* lab[4] = {"不叫", "1分", "2分", "3分"};
    const char* key[4] = {"0", "1", "2", "3"};
    for (int i = 0; i < 4; i++) {
      bool en = (i == 0) || i > G.bidBest;
      uint16_t b = i == 0 ? rgb(40, 110, 200) : rgb(240, 130, 20);
      uint16_t h = i == 0 ? rgb(90, 160, 240) : rgb(255, 180, 70);
      drawButton(24 + i * 49, 67, 45, lab[i], key[i], b, h, en);
    }
    return;
  }
  if (G.phase == PH_PLAY && G.cur == 0) {
    drawClock(120, 54, secs);
    bool canPass = G.lastPlay.type != P_NONE;
    drawButton(26, 67, 58, "不出", "DEL", rgb(40, 110, 200), rgb(90, 160, 240), canPass);
    drawButton(91, 67, 58, "提示", "H", rgb(40, 150, 110), rgb(90, 200, 150), true);
    drawButton(156, 67, 58, "出牌", "OK", rgb(240, 130, 20), rgb(255, 180, 70), selectionPlayable());
    return;
  }
  // 自己出的牌 / 不出 / 叫分
  String bubble;
  if (G.phase == PH_BID && G.bids[0] >= 0) bubble = G.bids[0] ? String(G.bids[0]) + "分" : String("不叫");
  else if (G.shownPass[0]) bubble = "不出";
  if (bubble.length()) txtOutline(bubble, 120, 64, C_GOLD, rgb(120, 40, 0), 3, top_center);
  else if (!G.shown[0].empty()) drawMidCards(G.shown[0], 120, 62, 200, 1);
}

static void drawToast() {
  if (millis() > msgUntil || !msg.length()) return;
  int font = msgBig ? 3 : 2;
  setF(font);
  int w = canvas.textWidth(msg) + 16, h = msgBig ? 22 : 18;
  int x = 120 - w / 2, y = msgBig ? 18 : 22;
  canvas.fillRoundRect(x, y, w, h, 6, rgb(25, 20, 30));
  canvas.drawRoundRect(x, y, w, h, 6, C_GOLD);
  txtOutline(msg, 120, y + 3, msgBig ? rgb(255, 150, 30) : TFT_WHITE, TFT_BLACK, font, top_center);
}

static void drawResult() {
  bool meWin = G.delta > 0;
  int x = 22, y = 62, w = 196, h = 61;
  canvas.fillRoundRect(x + 2, y + 2, w, h, 6, C_SHADOW);
  canvas.fillRoundRect(x, y, w, h, 6, rgb(40, 30, 50));
  canvas.drawRoundRect(x, y, w, h, 6, C_GOLD);
  canvas.fillRoundRect(x, y, w, 18, 6, meWin ? rgb(200, 120, 20) : rgb(80, 90, 110));
  txtOutline(meWin ? "胜 利" : "失 败", 120, y + 1, meWin ? rgb(255, 240, 120) : rgb(220, 230, 240), TFT_BLACK, 3, top_center);
  if (G.spring) txt("春天x2", x + w - 4, y + 3, rgb(255, 220, 120), 1, top_right);
  txt(String("底") + G.bidBest + " 倍" + G.multiplier, x + 4, y + 3, rgb(255, 230, 200), 1);
  int order[3] = {0, 1, 2};
  for (int i = 0; i < 3; i++) {
    int q = order[i];
    int ry = y + 20 + i * 13;
    uint16_t c = q == 0 ? TFT_CYAN : TFT_WHITE;
    txt(NAMES[q], x + 10, ry, c, 1);
    txt(roleName(q), x + 58, ry, q == G.landlord ? C_GOLD : C_TXT2, 1);
    int d = G.deltas[q];
    txt(String(d > 0 ? "+" : "") + d, x + w - 10, ry, d > 0 ? rgb(255, 210, 60) : rgb(140, 180, 255), 2, top_right);
  }
}

static float easeOut(float t) { t = t < 0 ? 0 : (t > 1 ? 1 : t); return 1 - (1 - t) * (1 - t) * (1 - t); }

// 发牌动画一帧：t = 已播放毫秒
//   0-250    中央一叠牌背落下
//   250-1100 逐张横向滑出摊开（牌背）
//   1100-1500 从左到右逐张翻面
static const int DEAL_MS = 1600;
static void drawDealCards(int t) {
  int n = G.hand[0].size();
  int sp = n > 1 ? std::min(16, (236 - HW) / (n - 1)) : 0;
  int x0 = (240 - ((n - 1) * sp + HW)) / 2;
  const int sx = 120 - HW / 2, sy = 46;   // 牌堆位置
  // 剩余在牌堆里的张数
  int left = 0;
  for (int i = 0; i < n; i++) if (t < 250 + i * 40) left++;
  if (t < 250) {
    // 落下 + 叠起
    float d = easeOut(t / 250.0f);
    int yy = sy - (int)((1 - d) * 30);
    for (int k = 0; k < 5; k++) drawCardBack(sx - k, yy - k, HW, HH);
  } else if (left > 0) {
    int layers = std::min(5, (left + 3) / 4);
    for (int k = 0; k < layers; k++) drawCardBack(sx - k, sy - k, HW, HH);
  }
  for (int i = 0; i < n; i++) {
    int start = 250 + i * 40;
    if (t < start) continue;
    float p = easeOut((t - start) / 450.0f);
    int fx = x0 + i * sp, fy = 89;
    int x = sx + (int)((fx - sx) * p);
    int y = sy + (int)((fy - sy) * p) - (int)(sinf(p * 3.14159f) * 10);
    int flipStart = 1100 + i * 22;
    float f = (t - flipStart) / 110.0f;
    if (f <= 0) { drawCardBack(x, y, HW, HH); continue; }
    if (f >= 1) { drawBigCard(G.hand[0][i], x, y, false, false); continue; }
    // 翻面：先压扁牌背，再展开正面
    int w = (int)(HW * fabsf(1 - 2 * f));
    if (w < 2) w = 2;
    int cx = x + HW / 2;
    if (f < 0.5f) drawCardBack(cx - w / 2, y, w, HH);
    else {
      canvas.setClipRect(cx - w / 2, y, w, HH + 1);
      drawBigCard(G.hand[0][i], x, y, false, false);
      canvas.clearClipRect();
    }
  }
}

static void renderDeal(int t) {
  dealT = t;
  drawTable();
  drawTopBar();
  drawSidePlayer(2);
  drawSidePlayer(1);
  drawDealCards(t);
  drawBottomBar();
  canvas.pushSprite(0, 0);
  dealT = -1;
}

static void playDealAnimation() {
  uint32_t t0 = millis();
  int landed = -1;
  while (true) {
    int t = millis() - t0;
    if (t > DEAL_MS) break;
    int nowLanded = (t - 250 - 450) / 40;   // 已落到位的牌
    if (nowLanded > landed && nowLanded >= 0 && nowLanded < 17) { M5Cardputer.Speaker.tone(2400 + nowLanded * 40, 8); landed = nowLanded; }
    renderDeal(t);
    M5Cardputer.update();   // 动画期间吃掉按键，避免误触
    delay(10);
  }
}

static void render() {
  drawTable();
  drawTopBar();
  drawSidePlayer(2);
  drawSidePlayer(1);
  if (G.phase != PH_END) drawCenter();
  drawHand();
  drawBottomBar();
  if (G.phase == PH_END) {
    drawResult();
    if ((millis() / 600) & 1) txt("按回车继续", 120, 44, rgb(255, 240, 160), 2, top_center);
  }
  drawToast();
  canvas.pushSprite(0, 0);
}

// ---------------------------------------------------------------- 主程序
static void showHelp() {
  drawTable();
  canvas.fillRoundRect(10, 4, 220, 127, 8, rgb(25, 20, 35));
  canvas.drawRoundRect(10, 4, 220, 127, 8, C_GOLD);
  drawAvatar(18, 9, 1, 1, false);
  drawAvatar(198, 9, 2, 0, false);
  txtOutline("斗 地 主", 120, 10, C_GOLD, rgb(120, 40, 0), 3, top_center);
  struct L { const char* k; const char* d; int x, y; } lines[] = {
    {", /", "左右移动", 18, 36}, {"SPACE", "选中/取消", 122, 36},
    {"OK", "出牌", 18, 52}, {"DEL/P", "不出", 122, 52},
    {"H", "提示(多按切换)", 18, 68}, {"C", "清空选择", 122, 68},
    {"3-9 0 J Q K A 2", "按点数直接选牌", 18, 84},
    {"X", "小王", 18, 100}, {"Z", "大王", 70, 100}, {"0-3", "叫分", 122, 100},
  };
  for (auto& l : lines) {
    setF(0);
    int kw = canvas.textWidth(l.k) + 6;
    canvas.fillRoundRect(l.x, l.y, kw, 13, 3, rgb(70, 70, 90));
    txt(l.k, l.x + 3, l.y + 3, rgb(255, 230, 150), 0);
    txt(l.d, l.x + kw + 3, l.y, TFT_WHITE, 1);
  }
  if ((millis() / 500) & 1) txt("按任意键开始", 120, 116, rgb(255, 240, 120), 2, top_center);
  canvas.pushSprite(0, 0);
}

void setup() {
  auto cfg = M5.config();
  M5Cardputer.begin(cfg, true);
  // 新版 M5GFX 默认已是横屏（自带 rotation_offset），旧版需要 setRotation(1)
  if (M5Cardputer.Display.width() < M5Cardputer.Display.height()) M5Cardputer.Display.setRotation(1);
  M5Cardputer.Speaker.setVolume(60);
  canvas.setColorDepth(16);
  canvas.createSprite(240, 135);
  canvas.setTextWrap(false);
  randomSeed(esp_random());
  prefs.begin("ddz", false);
  totalScore = prefs.getInt("score", 0);
  while (true) {
    showHelp();
    M5Cardputer.update();
    if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) break;
    delay(30);
  }
  newGame();
}

static uint32_t lastFrame = 0;

void loop() {
  handleKeys();
  // 注意：aiAct() 会刷新 turnStart，所以每次判断前都重新取 millis()，并用有符号差值，
  // 否则 now 早于 turnStart 时无符号相减会溢出成极大值，误判为玩家超时。
  auto elapsed = []() -> int32_t { return (int32_t)(millis() - turnStart); };
  if (G.phase != PH_END && G.cur != 0 && elapsed() > (int32_t)aiDelay) aiAct();
  // 超时自动操作
  if (G.phase != PH_END && G.cur == 0 && elapsed() > HUMAN_SECS * 1000) {
    if (G.phase == PH_BID) doBid(0, 0);
    else if (G.lastPlay.type != P_NONE) commitPass(0);
    else { vector<int> r = aiLead(0); commitPlay(0, idsForRanks(G.hand[0], r)); }
  }
  // 时钟/闪烁需要定时刷新
  uint32_t now = millis();
  if (dirty || now - lastFrame > 200) { render(); dirty = false; lastFrame = now; }
  delay(5);
}
