#
# To learn more about a Podspec see http://guides.cocoapods.org/syntax/podspec.html
#
Pod::Spec.new do |s|
  s.name             = 'just_audio_web'
  s.version          = '0.0.1'
  s.summary          = 'No-op implementation of just_audio_web web plugin to avoid build issues on iOS'
  s.description      = <<-DESC
temp fake just_audio_web plugin
                       DESC
  s.homepage         = 'https://github.com/PieroSoria/audio_workspace/tree/main/packages/just_audio/just_audio_web'
  s.license          = { :file => '../LICENSE' }
  s.author           = { 'Your Company' => 'email@example.com' }
  s.source           = { :path => '.' }
  s.source_files = 'Classes/**/*'
  s.public_header_files = 'Classes/**/*.h'
  s.dependency 'Flutter'

  s.ios.deployment_target = '15.0'
end
