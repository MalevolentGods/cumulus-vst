"""Time the private OpenStudio build's VST3 save stages. Restore its JUCE source after building."""
from pathlib import Path
import hashlib
import subprocess

BUILD = Path(__file__).resolve().parents[2]/"build/openstudio-diagnostic"
HEADER = BUILD/"_deps/juce-src/modules/juce_audio_processors_headless/format_types/juce_VST3PluginFormatImpl.h"
EXPECTED = "1a1eb6afa7f7621dcadc2b48a3bf4e57fe333da8c1d59a953a6e80ac6d38985d"

# Message-thread observations only. Defer reporting until instance destruction.
PROBE = r"""
    struct C6StateTimes {
        using Clock = std::chrono::steady_clock;
        using Ns = std::chrono::nanoseconds;
        static long long now() {
            return std::chrono::duration_cast<Ns>(Clock::now().time_since_epoch()).count();
        }
        struct Save { long long bytes, component, encoding, xml, total; };
        Save rows[512]{};
        size_t used{};
        ~C6StateTimes() {
            for(size_t i=0; i<used; ++i) {
                auto s=rows[i];
                std::fprintf(stderr, "C6_STATE_NS %lld %lld %lld %lld %lld\n",
                             s.bytes,s.component,s.encoding,s.xml,s.total);
            }
        }
    } c6Times;
"""


def instrument(text):
    def insert(anchor, before="", after=""):
        nonlocal text
        if text.count(anchor) != 1:
            raise ValueError(f"Missing or ambiguous save site {anchor}")
        text = text.replace(anchor, before+anchor+after)

    insert("    void getStateInformation (MemoryBlock& destData) override\n    {",
           before=PROBE, after="""
        const auto c6Start=C6StateTimes::now();
        C6StateTimes::Save c6Save{};
""")
    insert('holder->component, "IComponent"', after=", &c6Save")
    insert("static void appendStateFrom (XmlElement& head, VSTComSmartPtr<Type>& object, const String& identifier",
           after=", C6StateTimes::Save* sample=nullptr")
    insert("            const auto result = object->getState (&stream);",
           before="            const auto entry=C6StateTimes::now();\n",
           after="\n            const auto returned=C6StateTimes::now();")
    insert("addTextElement (info.toBase64Encoding());", after="""
                if(sample) {
                    sample->encoding=C6StateTimes::now()-returned;
                    sample->component=returned-entry;
                    sample->bytes=stream.getSize();
                }""")
    insert("        AudioProcessor::copyXmlToBinary (state, destData);",
           before="        const auto c6Xml=C6StateTimes::now();\n", after="""
        const auto c6End=C6StateTimes::now();
        c6Save.xml=c6End-c6Xml;
        c6Save.total=c6End-c6Start;
        if(c6Times.used<512) c6Times.rows[c6Times.used++]=c6Save;""")
    return text


if __name__ == "__main__":
    original = HEADER.read_bytes()
    if hashlib.sha256(original).hexdigest() != EXPECTED:
        raise SystemExit("Unexpected JUCE source. Check the OpenStudio tag and patches.")
    modified = instrument(original.decode()).encode()
    try:
        HEADER.write_bytes(modified)
        subprocess.run(["cmake","--build",BUILD,"--target","OpenStudio","-j","8"],check=True)
    finally:
        HEADER.write_bytes(original)
