# Synthetic inputs and semantic checks only. No clipboard or file access.
function Set-WordFixture($Document, [string]$Marker) {
 $chinese = [string][char]0x4e2d + [char]0x6587
 $Document.Content.Text = "$Marker $chinese link`rFirst`rSecond"
 $Document.Range(0,$Marker.Length).Bold = -1
 $start = $Marker.Length + 4
 $null = $Document.Hyperlinks.Add($Document.Range($start,$start+4),'https://example.org/')
 $Document.Range($Document.Paragraphs.Item(2).Range.Start,$Document.Content.End).ListFormat.ApplyOutlineNumberDefault()
 $Document.Paragraphs.Item(3).Range.ListFormat.ListIndent()
}

function Test-WordFixture($Document, [string]$Marker) {
 $chinese = [string][char]0x4e2d + [char]0x6587
 $text = $Document.Content.Text.TrimEnd([char]13) -ceq "$Marker $chinese link`rFirst`rSecond"
 $bold = $Document.Range(0,$Marker.Length).Bold -eq -1 -and $Document.Range($Marker.Length,$Marker.Length+1).Bold -eq 0
 $link = $Document.Hyperlinks.Count -eq 1 -and $Document.Hyperlinks.Item(1).Address -ceq 'https://example.org/' -and $Document.Hyperlinks.Item(1).Range.Text -ceq 'link'
 $first = $Document.Paragraphs.Item(2).Range
 $second = $Document.Paragraphs.Item(3).Range
 $levels = $first.ListFormat.ListLevelNumber -eq 1 -and $second.ListFormat.ListLevelNumber -eq 2 -and $second.ParagraphFormat.LeftIndent -gt $first.ParagraphFormat.LeftIndent
 return @{phase='pasted';textMatched=$text;bold=$bold;link=$link;levels=$levels;verified=($text -and $bold -and $link -and $levels)}
}

function Set-ExcelFixture($Sheet, [string]$Marker) {
 $Sheet.Range('A1').Value2=$Marker
 $Sheet.Range('A1').Font.Bold=$true
 $Sheet.Range('A2').Value2=[double]17
 $Sheet.Range('B2').Formula='=A2*2'
 $Sheet.Range('A3').Value2=[double]7
 $Sheet.Range('B3').Value2=[double]5
 $Sheet.Range('C3').Formula='=A3+B3'
 $Sheet.Range('C3').Font.Bold=$true
}

function Test-ExcelFixture($Sheet, [string]$Marker) {
 $Sheet.Calculate()
 $text = $Sheet.Range('A1').Value2 -ceq $Marker
 $bold = $Sheet.Range('A1').Font.Bold -and $Sheet.Range('C3').Font.Bold
 $formula = $Sheet.Range('B2').Formula -eq '=A2*2' -and $Sheet.Range('B2').Value2 -eq 34 -and $Sheet.Range('C3').Formula -eq '=A3+B3'
 $inputs = $Sheet.Range('A3').Value2 -eq 7 -and $Sheet.Range('B3').Value2 -eq 5
 $before = $Sheet.Range('C3').Value2 -eq 12
 $Sheet.Range('A3').Value2=[double]8
 $Sheet.Calculate()
 $recalculated = $before -and $Sheet.Range('C3').Value2 -eq 13
 return @{phase='pasted';textMatched=$text;bold=$bold;formula=$formula;inputs=$inputs;recalculated=$recalculated;verified=($text -and $bold -and $formula -and $inputs -and $recalculated)}
}
