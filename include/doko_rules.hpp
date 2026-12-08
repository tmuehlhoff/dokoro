#ifndef DOKORO_RULES_HPP
#define DOKORO_RULES_HPP

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "card.hpp"
#include "config.hpp"

namespace doko {

enum class GameType : uint8_t {
    NORMAL = 0,
    FARBSOLO_KREUZ,
    FARBSOLO_PIK,
    FARBSOLO_HERZ,
    FARBSOLO_KARO,
    DAMENSOLO,
    BUBENSOLO,
    FLEISCHLOSER,
};

inline constexpr char const *GAME_TYPE_NAMES[8] = {
    "NORMAL", "FARBSOLO_KREUZ", "FARBSOLO_PIK", "FARBSOLO_HERZ",
    "FARBSOLO_KARO", "DAMENSOLO", "BUBENSOLO", "FLEISCHLOSER"};

enum class Announcement : uint8_t {
    NONE = 0,
    RE,
    KONTRA,
    KEINE_90,
    KEINE_60,
    KEINE_30,
    SCHWARZ,
};

struct TrickPlay {
    int player = -1;
    Card card;
};

struct TrickResult {
    int winner = -1;
    int winning_card_idx = -1;
    int points = 0;
    bool contains_dulle = false;
    bool contains_fuchs = false;
};

class TrumpTable {
  public:
    explicit TrumpTable(GameType type);
    GameType type() const { return type_; }
    [[nodiscard]] bool is_trump(Card c) const;
    [[nodiscard]] int trump_order(Card c) const;
    [[nodiscard]] int suit_rank(Card c) const;
    [[nodiscard]] int num_trump_types() const;

  private:
    GameType type_;
    bool normal_spiel_;
    Suit solo_suit_ = Suit::KREUZ;
    bool is_farbsolo_trump(Card c) const;
    bool is_damen_trump(Card c) const;
    bool is_buben_trump(Card c) const;
    int farbsolo_trump_order(Card c) const;
};

class DoppelkopfEngine {
  public:
    explicit DoppelkopfEngine(const Config &cfg);
    void set_game_type(GameType t);
    void set_announcement(int team, Announcement a);
    void set_re(int team) { set_announcement(team, Announcement::RE); }
    void set_kontra(int team) { set_announcement(team, Announcement::KONTRA); }
    void set_zweite_dulle_sticht(bool v);
    void set_karlchen_fangen(bool v);

    TrickResult evaluate_trick(const std::vector<TrickPlay> &trick);
    [[nodiscard]] int trick_winner_index(const std::vector<TrickPlay> &trick) const;
    [[nodiscard]] std::vector<Card> legal_plays(const std::vector<Card> &hand,
                                                const Card &led_card,
                                                bool trump_broken) const;
    [[nodiscard]] bool is_valid_play(const std::vector<Card> &hand,
                                     const Card &led_card,
                                     bool trump_broken,
                                     Card played) const;
    [[nodiscard]] static int card_points(Card c);
    [[nodiscard]] static int trick_points(const std::vector<Card> &cards);
    [[nodiscard]] static int total_points() { return 240; }
    [[nodiscard]] bool doppelkopf_bonus(int team_points) const;
    [[nodiscard]] bool fuchs_gefangen(const std::vector<TrickResult> &tricks,
                                      int team) const;
    [[nodiscard]] bool karlchen(const std::vector<TrickResult> &tricks,
                                int team) const;
    [[nodiscard]] bool has_hochzeit(const std::vector<Card> &hand) const;

    [[nodiscard]] GameType game_type() const { return game_type_; }
    [[nodiscard]] const TrumpTable &trumps() const { return engine_; }
    [[nodiscard]] const Config &config() const { return cfg_; }
    [[nodiscard]] int team_points(int team) const { return team_points_[team]; }
    void add_team_points(int team, int pts);
    [[nodiscard]] Announcement announcement(int team) const {
        return announcements_[team];
    }

  private:
    const Config &cfg_;
    TrumpTable engine_;
    GameType game_type_ = GameType::NORMAL;
    Announcement announcements_[2] = {Announcement::NONE, Announcement::NONE};
    int team_points_[2] = {0, 0};
    bool zweite_dulle_sticht_ = false;
    bool karlchen_fangen_ = false;
    [[nodiscard]] bool beats(Card challenger, Card current,
                             bool led_is_trump) const;
};

class IDokoAgent {
  public:
    virtual ~IDokoAgent() = default;
    virtual std::string name() const = 0;
    virtual Card select_card(const std::vector<Card> &hand,
                             const std::vector<Card> &legal,
                             const std::vector<TrickPlay> &current_trick,
                             const std::vector<Card> &known_played,
                             GameType game_type) = 0;
};

class HeuristicDokoBot : public IDokoAgent {
  public:
    std::string name() const override { return "HeuristicBot"; }
    Card select_card(const std::vector<Card> &hand,
                     const std::vector<Card> &legal,
                     const std::vector<TrickPlay> &current_trick,
                     const std::vector<Card> &known_played,
                     GameType game_type) override;
};

class FreeDokoNetworkAdapter : public IDokoAgent {
  public:
    explicit FreeDokoNetworkAdapter(std::string host = "127.0.0.1",
                                    int port = 5000);
    ~FreeDokoNetworkAdapter();
    FreeDokoNetworkAdapter(const FreeDokoNetworkAdapter &) = delete;
    FreeDokoNetworkAdapter &operator=(const FreeDokoNetworkAdapter &) = delete;
    std::string name() const override { return "FreeDokoNetwork"; }
    Card select_card(const std::vector<Card> &hand,
                     const std::vector<Card> &legal,
                     const std::vector<TrickPlay> &current_trick,
                     const std::vector<Card> &known_played,
                     GameType game_type) override;
    bool connect();
    void disconnect();

  private:
    std::string host_;
    int port_;
    bool connected_ = false;
};

} // namespace doko

#endif // DOKORO_RULES_HPP
