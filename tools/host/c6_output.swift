// Read the designated output without changing the user's default device.
import CoreAudio
import Foundation

func read<T>(_ id: AudioObjectID, _ key: AudioObjectPropertySelector,
             _ value: inout T) -> Bool {
    var address = AudioObjectPropertyAddress(mSelector: key, mScope: kAudioObjectPropertyScopeGlobal,
                                            mElement: kAudioObjectPropertyElementMain)
    return withUnsafeMutableBytes(of: &value) { bytes in
        var size = UInt32(bytes.count)
        return AudioObjectGetPropertyData(id, &address, 0, nil, &size, bytes.baseAddress!) == noErr
            && size == bytes.count
    }
}

var devices = AudioObjectPropertyAddress(mSelector: kAudioHardwarePropertyDevices,
                                          mScope: kAudioObjectPropertyScopeGlobal,
                                          mElement: kAudioObjectPropertyElementMain)
var bytes: UInt32 = 0
let system = AudioObjectID(kAudioObjectSystemObject)
guard AudioObjectGetPropertyDataSize(system, &devices, 0, nil, &bytes) == noErr, bytes > 0 else { exit(1) }
var ids = [AudioObjectID](repeating: 0, count: Int(bytes)/MemoryLayout<AudioObjectID>.size)
guard AudioObjectGetPropertyData(system, &devices, 0, nil, &bytes, &ids) == noErr else { exit(1) }
for id in ids {
    var name: Unmanaged<CFString>?
    guard read(id, kAudioObjectPropertyName, &name), let name,
          name.takeRetainedValue() as String == "Mac Studio Speakers" else { continue }
    var rate: Float64 = 0
    var frames: UInt32 = 0
    guard read(id, kAudioDevicePropertyNominalSampleRate, &rate),
          read(id, kAudioDevicePropertyBufferFrameSize, &frames), rate > 0, frames > 0 else { exit(1) }
    print(Int(rate), frames)
    exit(0)
}
exit(1)
