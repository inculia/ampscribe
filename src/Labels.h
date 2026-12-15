#pragma once
#include "Params.h"
enum Cmd { Previous=N, Choose, Next, BankA, BankB, Copy, Reset, Power, Help, LockKey, ClassicKey, LiveKey,
           LoadFile, Learn, SaveVoice, ClearFile, RecallAI, Advanced, Popup=40, CloseAdvanced=Popup+NP,
           EQSwitch, ResetBands, OnlyEQ, WithAmp, ClearTake, Band };
constexpr bool isBand(int id){return id>=Band&&id<Band+tt::bands;}
constexpr const char* hint(int id){
 switch(id){
 case LoadFile: return "ギター単独の WAV / MP3 / FLAC または保存した音色を開きます。";
 case Learn: return "参考音源に合わせて約 5 秒弾くと、ギターの違いを補正できます。";
 case SaveVoice: return "音色と解析結果を .ttai ファイルに保存します。音声は含みません。";
 case ClearFile: return "参考音源、演奏補正と手動 EQ を外します。アンプのつまみは保ちます。";
 case Match: return "左右にドラッグして EQ の量を調整。0% でもアンプ補正は残ります。";
 case Advanced: return "14 バンド EQ の調整と、演奏に合わせたアンプ補正の切り替え。";
 case Input: return "入力感度。強く弾いた時に IN が −12 dB 前後になるように調整。";
 case RecallAI: return "音源から推定したアンプと初期設定に戻します。演奏での補正も解除します。";
 case Sparkle: return "高音のきらめき。弱く弾いた時の弦の粒立ちを調整。硬ければ少し下げます。";
 case Drive: return "歪みの深さ。上げるほど音が太く伸び、下げると弦の粒が残ります。";
 case Tight: return "歪ませる前に低域を整理。右に回すとミュートの輪郭が締まります。";
 case Cab: return "キャビネットの高域。上げると明るく、下げると落ち着いた音に。";
 case Body: return "低い弦の厚み。細く感じたら上げ、こもったら下げます。";
 case Smooth: return "高域のざらつき。右に回すと耳に刺さる成分を抑えます。";
 case Sag: return "強く弾いた時の沈み込み。上げるとアタックが柔らかくなります。";
 case Mix: return "加工音の割合。直録りのギターなら 100% がおすすめ。";
 case Output: return "最終音量。歪みを変えずに OUT のピークを調整します。";
 case Mid: return "中域の押し出し。上げるとバンドの中でフレーズが聴き取りやすくなります。";
 case Presence: return "ピッキングの明瞭さ。上げるとコードの輪郭が前に出ます。";
 case Gate: return "無音時のノイズを抑えます。余韻が切れたら下げてください。左端でオフ。";
 case Width: return "左右の広がり。別々に録ったギターを左右に振る時は 0% に。";
 case Touch: return "右に回すほど、弱く弾いた時やギターの音量を絞った時に歪みが薄れます。";
 case Room: return "キャビネットの周りの短い反射音。タイトなリフには 10〜15% が目安です。";
 case LockKey: return "鍵を閉じると音色の切替やリセットでも INPUT を維持します。";
 case ClassicKey: return "TOUCH と ROOM をオフにします。音源の補正はそのままです。";
 case LiveKey: return "弾き方に応じた歪みと、短い部屋鳴りを有効にします。";
 case Previous: return "前の音色に切り替えます。";
 case Next: return "次の音色に切り替えます。";
 case Choose: return "アンプを選び直すと、演奏補正と手動 EQ がリセットされます。";
 case BankA: case BankB: return "A と B を切り替えて、異なる設定を聴き比べます。";
 case Copy: return "今の設定をもう一方に上書きコピー。切り替えてから調整できます。";
 case Reset: return "選択中のプリセットに戻します。もう一方の設定は残ります。";
 case Power: return "アンプとバイパスを切り替えます。バイパス時は入力音がそのまま出ます。";
 case Help: return "操作ガイドを開く・閉じる";
 default: return "つまみを上下にドラッグ　 /　Shift で微調整　 /　ダブルクリックで初期値";
 }
}
constexpr const char* guide[]={
 "生ギターをつないで始める",
 "US Sparkle は澄んだ音、US Edge は強く弾くと軽く歪みます。SPARKLE で輝きを調整。",
 "強く弾いて IN を −12 dB 前後に調整。鍵を閉じると INPUT を共有できます。",
 "音源を使う場合",
 "ギター単独の音源を開くと AI がアンプを推定。別のアンプを試しても「AI 推定」で戻れます。",
 "演奏で補正・保存",
 "「演奏で補正」で約 5 秒弾きます。ADVANCED で EQ を調整し、アンプ補正を切り替えます。",
 "プロジェクトには今の音色を記録。ほかの曲でも使うときは「保存」を押します。",
 "BASE と LIVE を聴き比べる",
 "LIVE では TOUCH で強弱への反応、ROOM で部屋鳴りを調整。BASE で両方を切ります。",
 "音色を選択","設定と補正をコピーしました。","アンプの初期値に戻しました。","閉じる","操作ガイド",
 "入力音のみ再生中。右上の電源ボタンでアンプをオンにできます。",
 "INPUT を共有します。音色を変えても入力感度はそのままです。",
 "共有を解除しました。次の音色切替でその音色の INPUT を呼び出します。",
 "BASE に切り替えました。TOUCH と ROOM の値は保持しています。",
 "LIVE に切り替えました。TOUCH と ROOM が有効です。",
 "音源を解析しました。そのまま弾くか「演奏で補正」で調整できます。",
 "演奏に合わせました。MATCH で補正量を調整できます。",
 "補正を外しました。アンプの設定はそのままです。",
 "音源を開けません。ファイルの形式と場所を確認してください。",
 "モノかステレオの WAV / MP3 / FLAC を選んでください。",
 "音が短すぎます。数秒以上の演奏でお試しください。",
 "十分な音がありません。ギターの音量やファイルの内容をご確認ください。",
 "音色データを読み込めませんでした。現在の音色を維持します。",
 "処理に必要なメモリを確保できませんでした。",
 "先に参考音源を開いてください。",
 "補正を中止しました。","音色を保存しました。","音色を呼び出しました。",
 "音色を保存できませんでした。ほかの保存先をお試しください。",
 "ギターの入力を待っています。参考に近い弾き方で 5 秒ほど弾いてください。",
 "音源を解析しています。完了するまで現在の音色で演奏できます。",
 "時間内に入力がありません。Sonar の入力エコーと再生を確認してください。",
 "音源を開く","解析中","演奏で補正","キャンセル","保存","補正済み","自動補正","入力待ち",
 "演奏中","ドロップにも対応","参考音源","やり直す","アンプの電源をオンにしてから補正してください。",
 "AI 推定","解析したアンプと設定に戻しました。",
 "EQ とアンプを補正しました。ADVANCED で違いを確認できます。",
 "今回は EQ のみ補正しました。強弱をつけてもう一度お試しください。",
 "手動の調整を戻しました。","演奏補正を解除しました。手動の調整はそのままです。",
 "補正中にアンプ設定が変わりました。設定を決めてから再度お試しください。"
};
