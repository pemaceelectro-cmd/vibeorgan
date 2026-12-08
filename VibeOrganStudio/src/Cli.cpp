#include "Midi.h"
#include "VoiceAnalysis.h"
#include <iostream>
int main(int argc, char** argv) {
    try {
        using namespace studio;
        if(argc==5&&std::string(argv[1])=="tune-bank") {
            auto result=calibrateBank(read(fs::u8path(argv[2])),{},[](int n){if(n%16==0)std::cerr<<n<<" / 128\n";});
            write(fs::u8path(argv[3]),result.voice);
            write(fs::u8path(argv[4]),{{"verified",result.verified},{"failed",result.failed},{"excluded",result.excluded},{"notes",result.results}});
            std::cout<<result.verified<<" verified, "<<result.failed<<" failed, "<<result.excluded<<" excluded\n";
            return result.failed?3:0;
        }
        if(argc==3&&std::string(argv[1])=="validate") {
            auto j=read(fs::u8path(argv[2]));
            auto type=j.at("format");
            if(type=="organ-studio-bank")validateVoice(j);
            else if(type=="organ-studio-stop")validateStop(j);
            else if(type=="organ-studio-organ")engine(j);
            else if(type=="organ-midi") {
                validateProject(j);
                engine(j.at("organ"));
            } else throw std::runtime_error("Unknown document format");
            std::cout<<"Valid document\n";
            return 0;
        }
        if(argc==4&&std::string(argv[1])=="render") {
            exportWav(fs::u8path(argv[3]), read(fs::u8path(argv[2])));
            return 0;
        }
        if(argc==5&&std::string(argv[1])=="project") {
            write(fs::u8path(argv[4]), newProject(read(fs::u8path(argv[2])), readMidi(fs::u8path(argv[3]))));
            return 0;
        }
        std::cerr<<"studio_cli validate document | project organ midi output.midi.json | render project.midi.json output.wav | tune-bank input.voice.organ output.voice.organ report.json\n";
        return 1;
    } catch(const std::exception& e) {
        std::cerr<<e.what()<<'\n';
        return 2;
    }
}
