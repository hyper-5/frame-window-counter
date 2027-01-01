#include "JsonParser.hpp"
#include "EchoParser.hpp"
#include "../../Common.hpp"
#include <matjson.hpp>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace JsonParser {
    void writeFile(
        const std::filesystem::path& path,
        const std::vector<FrameAction>& exportList,
        double fps
    ) {
        std::ofstream f(path.string(), std::ios::out);
        if (!f) {
            throw std::runtime_error("Failed to open file for writing.");
        }

        std::vector<matjson::Value> arr;
        int inputCounter = 1;

        auto attachCustomFields = [](matjson::Value& obj, const FrameAction& act) {
            if (!act.customName.empty()) {
                obj["customName"] = act.customName;
            }
            if (!act.note.empty()) {
                obj["note"] = act.note;
            }
        };

        for (const auto& act : exportList) {
            if (!act.shouldDraw) continue;

            double base_frame = static_cast<double>(act.frame) + act.frameOffset;
            int k = act.ifCount > 0 ? act.ifCount : 1;
            double fw = (act.frameWindow <= 0.0) ? 1.0 : act.frameWindow;

            if (k <= 1) {
                matjson::Value fwVal = act.isWindowEmpty ? matjson::Value("-") : matjson::Value(fw);
                matjson::Value obj = matjson::makeObject({
                    {"input", inputCounter++},
                    {"timePosition", base_frame},
                    {"frameWindow", fwVal},
                    {"isPlayer2", act.isPlayer2},
                    {"isHold", act.isHold},
                    {"button", act.button}
                });
                attachCustomFields(obj, act);
                arr.push_back(std::move(obj));
            }
            else {
                double w_main = std::max(fw - (k - 1.0) / k, 1.0 / k);
                double w_sub = 1.0 / k;
                matjson::Value mainFwVal = act.isWindowEmpty ? matjson::Value("-") : matjson::Value(w_main);
                matjson::Value subFwVal = act.isWindowEmpty ? matjson::Value("-") : matjson::Value(w_sub);

                matjson::Value mainObj = matjson::makeObject({
                    {"input", inputCounter++},
                    {"timePosition", base_frame},
                    {"frameWindow", mainFwVal},
                    {"isPlayer2", act.isPlayer2},
                    {"isHold", act.isHold},
                    {"button", act.button}
                });
                attachCustomFields(mainObj, act);
                arr.push_back(std::move(mainObj));

                for (int s = 1; s < k; ++s) {
                    double sub_frame = base_frame + static_cast<double>(s) / static_cast<double>(k);
                    arr.push_back(matjson::makeObject({
                        {"input", inputCounter++},
                        {"timePosition", sub_frame},
                        {"frameWindow", subFwVal},
                        {"isPlayer2", act.isPlayer2},
                        {"isHold", act.isHold},
                        {"button", act.button}
                    }));
                }
            }
        }

        matjson::Value rootObject = matjson::makeObject({
            {"format", "nandl-calculator"},
            {"version", 1},
            {"settings", matjson::makeObject({
                {"gameFps", fps},
                {"windowFps", fps},
                {"respawnSeconds", 0},
                {"timeUnit", "frames"}
            })},
            {"frameWindows", arr}
        });
        f << rootObject.dump(2);
    }

    void parseFile(
        const std::filesystem::path& path,
        double& parsedFps,
        bool& updateFps,
        std::vector<FrameAction>& outActions
    ) {
        std::ifstream f(path.string());
        if (!f) throw std::runtime_error("Cannot open .json file");

        std::stringstream buffer;
        buffer << f.rdbuf();
        auto res = matjson::parse(buffer.str());
        if (!res.isOk()) {
            throw std::runtime_error("Failed to parse .json file");
        }

        auto root = res.unwrap();

        // 若为 .json 后缀的 Echo 宏，自动转交 EchoParser
        if (!root.contains("frameWindows") &&
            EchoParser::tryParseJson(root, parsedFps, updateFps, outActions)) {
            return;
        }

        if (root.contains("settings")) {
            parsedFps = root["settings"]["gameFps"].asDouble().unwrapOr(240.0);
            updateFps = true;
        }

        if (root.contains("frameWindows") && root["frameWindows"].isArray()) {
            for (auto& item : root["frameWindows"].asArray().unwrap()) {
                FrameAction act;
                double timePos = item["timePosition"].asDouble().unwrapOr(0.0);
                act.frame = static_cast<int>(std::floor(timePos));
                act.frameOffset = timePos - static_cast<double>(act.frame);
                act.button = std::clamp<int>(item["button"].asInt().unwrapOr(1), 1, 3);
                bool isWinEmpty = item.contains("isWindowEmpty") && item["isWindowEmpty"].asBool().unwrapOr(false);
                double fw = 1.0;

                if (!item.contains("frameWindow") || item["frameWindow"].isNull()) {
                    isWinEmpty = true;
                }
                else if (auto fwNum = item["frameWindow"].asDouble(); fwNum.isOk()) {
                    fw = fwNum.unwrap();
                }
                else if (auto fwStrRes = item["frameWindow"].asString(); fwStrRes.isOk()) {
                    std::string fwStr = fwStrRes.unwrap();
                    auto first = fwStr.find_first_not_of(" \t\r\n");
                    if (first == std::string::npos) {
                        isWinEmpty = true;
                    }
                    else {
                        auto last = fwStr.find_last_not_of(" \t\r\n");
                        fwStr = fwStr.substr(first, last - first + 1);
                        if (fwStr == "-") {
                            isWinEmpty = true;
                        }
                        else {
                            double parsed = parseWindowExpr(fwStr, -1.0);
                            if (parsed >= 0.0) {
                                fw = parsed;
                            }
                            else {
                                isWinEmpty = true;
                            }
                        }
                    }
                }
                else {
                    isWinEmpty = true;
                }

                act.isWindowEmpty = isWinEmpty;
                act.frameWindow = isWinEmpty ? 1.0 : fw;
                act.shouldDraw = !isWinEmpty;

                act.isPlayer2 = item.contains("isPlayer2")
                    ? item["isPlayer2"].asBool().unwrapOr(false)
                    : false;

                int ifVal = 1;
                if (item.contains("if")) {
                    ifVal = item["if"].asInt().unwrapOr(1);
                }
                else if (item.contains("swift")) {
                    int oldSwift = item["swift"].asInt().unwrapOr(0);
                    ifVal = oldSwift <= 0 ? 1 : (oldSwift + 1);
                }
                if (ifVal < 1) ifVal = 1;
                act.ifCount = ifVal;

                bool isHold = false;
                if (item.contains("isHold")) {
                    isHold = item["isHold"].asBool().unwrapOr(false);
                }
                else if (item.contains("hold")) {
                    isHold = item["hold"].asBool().unwrapOr(false);
                }
                else if (item.contains("down")) {
                    isHold = item["down"].asBool().unwrapOr(false);
                }
                act.isHold = isHold;

                if (item.contains("customName")) {
                    act.customName = item["customName"].asString().unwrapOr("");
                }
                if (item.contains("note")) {
                    act.note = item["note"].asString().unwrapOr("");
                }

                outActions.push_back(std::move(act));
            }
        }
    }
}