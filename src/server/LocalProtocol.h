#pragma once

#include "Match.h"
#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace riichi::local {
    struct Response {
        int status;
        std::string body;
    };

    class Service {
        struct Offer {
            struct Wait {
                int type;
                int unseen;
                bool noYaku;
            };
            Command command;
            std::string kind;
            std::string label;
            int tileIndex = -1;
            bool confirmResult = false;
            std::vector<Wait> waits;
            bool furiten = false;
        };

        Match match_;
        std::array<std::string, 4> codes_;
        std::array<std::string, 4> names_;
        std::array<std::vector<std::pair<std::string, Response>>, 4> requests_;
        std::uint64_t version_ = 1;
        std::array<bool, 4> resultConfirmed_{};
        std::array<bool, 4> autoWin_{};
        std::array<bool, 4> autoDeclineCalls_{};

        int seatFor(const std::string& code) const;
        void advanceForcedActions();
        std::vector<Offer> offersFor(int seat) const;
        std::string snapshotFor(int seat) const;

    public:
        Service();
        explicit Service(Match initialMatch, std::array<std::string, 4> names = {});
        explicit Service(std::array<std::string, 4> names);
        const std::array<std::string, 4>& codes() const {
            return codes_;
        }
        Response snapshot(const std::string& code) const;
        Response setAutomation(const std::string& code, bool autoWin,
                               bool autoDeclineCalls);
        Response submit(const std::string& code, std::uint64_t version,
                        const std::string& requestId, size_t offerId);
    };

    class TableRegistry {
        struct Table {
            std::array<std::string, 4> names{};
            std::array<std::string, 4> tokens{};
            std::array<std::string, 4> seatCodes{};
            size_t count = 0;
            std::unique_ptr<Service> service;
        };

        std::map<std::string, Table> tables_;
        std::pair<Table*, int> findToken(const std::string& token);

    public:
        Response join(std::string tableCode, std::string name);
        Response reconnect(const std::string& token);
        Response snapshot(const std::string& token);
        Response start(const std::string& token);
        Response setAutomation(const std::string& token, bool autoWin,
                               bool autoDeclineCalls);
        Response submit(const std::string& token, std::uint64_t version,
                        const std::string& requestId, size_t offerId);
    };
} // namespace riichi::local
