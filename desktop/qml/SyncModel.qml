import QtQuick

// Mantém um ListModel igual a uma lista (chave "uid") mexendo só no que mudou:
// assim o item na tela não é recriado e o texto digitado não se perde.
ListModel {
    id: m
    property var source: []
    onSourceChanged: sync()
    Component.onCompleted: sync()

    function indexOfUid(uid, from) {
        for (var i = from; i < count; ++i)
            if (get(i).uid === uid) return i
        return -1
    }
    function sync() {
        var list = source || [], keep = {}, i
        for (i = 0; i < list.length; ++i) keep[list[i].uid] = true
        for (i = count - 1; i >= 0; --i)
            if (!keep[get(i).uid]) remove(i)
        for (i = 0; i < list.length; ++i) {
            var at = indexOfUid(list[i].uid, i)
            if (at < 0) insert(i, list[i])
            else {
                if (at !== i) move(at, i, 1)
                set(i, list[i])
            }
        }
    }
}
