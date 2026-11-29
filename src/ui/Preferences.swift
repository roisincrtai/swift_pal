import Foundation

enum Preferences {
    private static let resourceSourceKey = "ResourceSourcePath"
    private static let saveBookmarkKey = "SaveDirectoryBookmark"
    private static let requiredFiles: Set<String> = ["data.mkf", "word.dat", "m.msg"]
    private static var accessedSaveDirectory: URL?

    static var containerGameDirectory: URL {
        let support = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0]
        return support.appendingPathComponent("Swift Pal", isDirectory: true)
            .appendingPathComponent("game", isDirectory: true)
    }

    static var defaultSaveDirectory: URL {
        let documents = FileManager.default.urls(for: .documentDirectory, in: .userDomainMask)[0]
        if ProcessInfo.processInfo.environment["APP_SANDBOX_CONTAINER_ID"] != nil {
            return documents
        }
        return documents.appendingPathComponent("Swift Pal", isDirectory: true)
    }

    static var resourceSource: String? {
        UserDefaults.standard.string(forKey: resourceSourceKey)
    }

    static var hasGameResources: Bool {
        isGameDirectory(containerGameDirectory)
    }

    static func isGameDirectory(_ url: URL) -> Bool {
        guard let names = try? FileManager.default.contentsOfDirectory(atPath: url.path) else {
            return false
        }
        return requiredFiles.isSubset(of: Set(names.map { $0.lowercased() }))
    }

    static func gameDirectory(within url: URL) -> URL? {
        if isGameDirectory(url) {
            return url
        }
        let children = (try? FileManager.default.contentsOfDirectory(
            at: url, includingPropertiesForKeys: [.isDirectoryKey], options: [.skipsHiddenFiles])) ?? []
        return children.sorted { $0.lastPathComponent < $1.lastPathComponent }.first { child in
            (try? child.resourceValues(forKeys: [.isDirectoryKey]).isDirectory) == true && isGameDirectory(child)
        }
    }

    static func installResources(from source: URL) throws {
        let fileManager = FileManager.default
        let destination = containerGameDirectory
        let parent = destination.deletingLastPathComponent()
        try fileManager.createDirectory(at: parent, withIntermediateDirectories: true)
        let partial = parent.appendingPathComponent("game.partial", isDirectory: true)
        if fileManager.fileExists(atPath: partial.path) {
            try fileManager.removeItem(at: partial)
        }
        try fileManager.copyItem(at: source, to: partial)
        if fileManager.fileExists(atPath: destination.path) {
            try fileManager.removeItem(at: destination)
        }
        try fileManager.moveItem(at: partial, to: destination)
        UserDefaults.standard.set(source.path, forKey: resourceSourceKey)
    }

    static var customSaveDirectory: URL? {
        guard let data = UserDefaults.standard.data(forKey: saveBookmarkKey) else {
            return nil
        }
        var stale = false
        guard let url = try? URL(resolvingBookmarkData: data, options: [.withSecurityScope], bookmarkDataIsStale: &stale)
        else {
            return nil
        }
        return url
    }

    static func saveDirectory() -> URL {
        guard let url = customSaveDirectory else {
            return defaultSaveDirectory
        }
        if accessedSaveDirectory != url {
            accessedSaveDirectory?.stopAccessingSecurityScopedResource()
            accessedSaveDirectory = url.startAccessingSecurityScopedResource() ? url : nil
        }
        return url
    }

    static func setSaveDirectory(_ url: URL?) throws {
        guard let url else {
            UserDefaults.standard.removeObject(forKey: saveBookmarkKey)
            return
        }
        let data = try url.bookmarkData(options: [.withSecurityScope], includingResourceValuesForKeys: nil, relativeTo: nil)
        UserDefaults.standard.set(data, forKey: saveBookmarkKey)
    }
}
